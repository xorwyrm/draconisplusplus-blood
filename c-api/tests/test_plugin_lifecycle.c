#define _XOPEN_SOURCE 700
#define _DARWIN_C_SOURCE // For mkdtemp on macOS.
#include <ftw.h>
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#include "../include/draconis_c.h"

static int failures = 0;

#define CHECK(cond)                                                   \
  do {                                                                \
    if (!(cond)) {                                                    \
      fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); \
      failures++;                                                     \
    }                                                                 \
  } while (0)

static int copy_file(const char* from, const char* to) {
  FILE* in = fopen(from, "rb");
  if (!in)
    return 0;
  FILE* out = fopen(to, "wb");
  if (!out) {
    fclose(in);
    return 0;
  }
  char buffer[8192];
  size_t got;
  int ok = 1;
  while ((got = fread(buffer, 1, sizeof(buffer), in)) > 0) {
    if (fwrite(buffer, 1, got, out) != got) {
      ok = 0;
      break;
    }
  }
  if (ferror(in))
    ok = 0;
  fclose(out);
  fclose(in);
  return ok;
}

static const DracPluginInfo* find_plugin(const DracPluginInfoList* list, const char* name) {
  for (size_t i = 0; i < list->count; ++i) {
    if (list->items[i].name && strcmp(list->items[i].name, name) == 0)
      return &list->items[i];
  }
  return NULL;
}

struct CollectJob {
  DracPlugin* plugin;
  DracCacheManager* cache;
  int failures;
};

static void* collect_thread(void* arg) {
  struct CollectJob* job = (struct CollectJob*)arg;
  for (int i = 0; i < 50; ++i) {
    if (DracPluginCollectData(job->plugin, job->cache) != DRAC_SUCCESS)
      job->failures++;
  }
  return NULL;
}

#ifdef __APPLE__
  #define LIBRARY_SUFFIX ".dylib"
#else
  #define LIBRARY_SUFFIX ".so"
#endif

static char home[] = "/tmp/drac-capi-test-XXXXXX";

static int remove_entry(const char* path, const struct stat* info, int type, struct FTW* walk) {
  (void)info, (void)type, (void)walk;
  return remove(path);
}

static void remove_home(void) { nftw(home, remove_entry, 16, FTW_DEPTH | FTW_PHYS); }

int main(int argc, char** argv) {
  if (!mkdtemp(home)) {
    perror("mkdtemp");
    return 1;
  }
  atexit(remove_home);
  char config_dir[512], cache_dir[512], data_dir[512], plugins_dir[512];
  snprintf(config_dir, sizeof(config_dir), "%s/config", home);
  snprintf(cache_dir, sizeof(cache_dir), "%s/cache", home);
  snprintf(data_dir, sizeof(data_dir), "%s/data", home);
  snprintf(plugins_dir, sizeof(plugins_dir), "%s/plugins", home);
  mkdir(plugins_dir, 0700);
  setenv("HOME", home, 1);
  setenv("XDG_CONFIG_HOME", config_dir, 1);
  setenv("XDG_CACHE_HOME", cache_dir, 1);
  setenv("XDG_DATA_HOME", data_dir, 1);
  unsetenv("DRAC_PLUGIN_PATH");

  size_t static_count = DracInitStaticPlugins();
  CHECK(static_count > 0);

  if (argc > 1) {
    char discovered_path[512];
    snprintf(discovered_path, sizeof(discovered_path), "%s/discovered_fixture" LIBRARY_SUFFIX, plugins_dir);
    CHECK(copy_file(argv[1], discovered_path));
    DracAddPluginSearchPath(plugins_dir);
  }
  DracAddPluginSearchPath(NULL);
  DracAddPluginSearchPath("/tmp/drac-capi-no-such-plugin-dir");

  DracInitPluginManager();

  DracPluginInfoList discovered = DracDiscoverPlugins();
  CHECK(discovered.count >= static_count);
  const DracPluginInfo* vpn = find_plugin(&discovered, "vpn_info");
  CHECK(vpn != NULL);
  if (vpn) {
    CHECK(vpn->version != NULL && vpn->version[0] != '\0');
    CHECK(vpn->author != NULL && vpn->author[0] != '\0');
    CHECK(vpn->description != NULL && vpn->description[0] != '\0');
  }
  const DracPluginInfo* format = find_plugin(&discovered, "json_format");
  CHECK(format != NULL);
  if (argc > 1) {
    const DracPluginInfo* dynamic = find_plugin(&discovered, "discovered_fixture");
    CHECK(dynamic != NULL);
    if (dynamic) {
      // Invalid/incompatible modules remain discoverable by name without metadata.
      CHECK(dynamic->version == NULL && dynamic->author == NULL && dynamic->description == NULL);
    }
  }
  DracFreePluginInfoList(&discovered);
  CHECK(discovered.items == NULL && discovered.count == 0);
  DracFreePluginInfoList(&discovered);

  CHECK(DracLoadPlugin(NULL) == NULL);
  CHECK(DracLoadPlugin("no_such_plugin") == NULL);
  // Output formats are not information providers.
  CHECK(DracLoadPlugin("json_format") == NULL);
  CHECK(DracLoadPluginFromPath(NULL) == NULL);
  CHECK(DracLoadPluginFromPath("") == NULL);
  CHECK(DracLoadPluginFromPath("/tmp/drac-capi-no-such-plugin.so") == NULL);
  if (argc > 1)
    CHECK(DracLoadPluginFromPath(argv[1]) == NULL);

  DracCacheManager* cache = DracCreateCacheManager();
  CHECK(cache != NULL);
  if (!cache) {
    fprintf(stderr, "cache manager creation failed\n");
    return 1;
  }

  // Null plugin/cache arguments.
  CHECK(DracPluginInitialize(NULL, cache) == DRAC_ERROR_INVALID_ARGUMENT);
  CHECK(DracPluginInitialize(NULL, NULL) == DRAC_ERROR_INVALID_ARGUMENT);
  CHECK(DracPluginSetConfig(NULL, "x") == DRAC_ERROR_INVALID_ARGUMENT);
  CHECK(DracPluginCollectData(NULL, cache) == DRAC_ERROR_INVALID_ARGUMENT);
  CHECK(!DracPluginIsReady(NULL));
  CHECK(!DracPluginIsEnabled(NULL));
  DracPluginFieldList empty_fields = DracPluginGetFields(NULL);
  CHECK(empty_fields.items == NULL && empty_fields.count == 0);
  CHECK(DracPluginGetLastError(NULL) == NULL);

  DracPlugin* plugin = DracLoadPlugin("vpn_info");
  CHECK(plugin != NULL);
  if (!plugin) {
    DracDestroyCacheManager(cache);
    DracShutdownPluginManager();
    return 1;
  }
  CHECK(!DracPluginIsReady(plugin));
  CHECK(DracPluginIsEnabled(plugin));
  CHECK(DracPluginSetConfig(plugin, NULL) == DRAC_SUCCESS);
  CHECK(DracPluginSetConfig(plugin, "enabled = true\n") == DRAC_SUCCESS);
  CHECK(DracPluginInitialize(plugin, NULL) == DRAC_ERROR_INVALID_ARGUMENT);
  CHECK(DracPluginInitialize(plugin, cache) == DRAC_SUCCESS);
  CHECK(DracPluginInitialize(plugin, cache) == DRAC_SUCCESS);
  CHECK(DracPluginIsReady(plugin));
  CHECK(DracPluginIsEnabled(plugin));

  CHECK(DracPluginCollectData(plugin, cache) == DRAC_SUCCESS);
  DracPluginFieldList fields = DracPluginGetFields(plugin);
  CHECK(fields.count >= 2);
  int saw_active = 0;
  int saw_interfaces = 0;
  for (size_t i = 0; i < fields.count; ++i) {
    DracPluginField* field = &fields.items[i];
    CHECK(field->key != NULL);
    if (strcmp(field->key, "active") == 0) {
      saw_active = 1;
      CHECK(field->value.type == DRAC_PLUGIN_FIELD_BOOL);
    }
    if (strcmp(field->key, "interfaces") == 0) {
      saw_interfaces = 1;
      CHECK(field->value.type == DRAC_PLUGIN_FIELD_OBJECT);
      for (size_t j = 0; j < field->value.objectValue.count; ++j) {
        DracPluginField* entry = &field->value.objectValue.items[j];
        CHECK(entry->key != NULL);
        CHECK(entry->value.type == DRAC_PLUGIN_FIELD_OBJECT);
      }
    }
  }
  CHECK(saw_active && saw_interfaces);
  DracFreePluginFieldList(&fields);
  CHECK(fields.items == NULL && fields.count == 0);
  DracFreePluginFieldList(&fields);

  char* last_error = DracPluginGetLastError(plugin);
  if (last_error) {
    CHECK(last_error[0] != '\0');
    DracFreeString(last_error);
  }

  // C handles serialize concurrent operations on one instance.
  struct CollectJob first = { plugin, cache, 0 };
  struct CollectJob second = { plugin, cache, 0 };
  pthread_t t1, t2;
  CHECK(pthread_create(&t1, NULL, collect_thread, &first) == 0);
  CHECK(pthread_create(&t2, NULL, collect_thread, &second) == 0);
  pthread_join(t1, NULL);
  pthread_join(t2, NULL);
  CHECK(first.failures == 0);
  CHECK(second.failures == 0);

  DracUnloadPlugin(plugin);

  // Configuration disables a provider before initialization.
  DracPlugin* disabled = DracLoadPlugin("vpn_info");
  CHECK(disabled != NULL);
  if (disabled) {
    CHECK(DracPluginSetConfig(disabled, "enabled = false\n") == DRAC_SUCCESS);
    CHECK(DracPluginInitialize(disabled, cache) == DRAC_SUCCESS);
    CHECK(!DracPluginIsEnabled(disabled));
    DracUnloadPlugin(disabled);
  }

  // Shutdown resets discovery and initialization; a later discovery works again.
  DracShutdownPluginManager();
  DracPluginInfoList again = DracDiscoverPlugins();
  CHECK(again.count >= static_count);
  DracFreePluginInfoList(&again);

  DracDestroyCacheManager(cache);
  DracShutdownPluginManager();

  if (failures != 0) {
    fprintf(stderr, "%d failure(s)\n", failures);
    return 1;
  }
  printf("plugin lifecycle C API: ok\n");
  return 0;
}
