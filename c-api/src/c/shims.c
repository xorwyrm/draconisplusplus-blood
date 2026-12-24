// Allocation, locking and recursive-struct helpers for the Blood C API.
// Blood computes the readouts; this file only owns the malloc/free boundary and
// the tagged union that the C header exposes.
#ifdef _WIN32
  #define WIN32_LEAN_AND_MEAN
  #include <windows.h>
#else
  #include <pthread.h>
#endif
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "../../include/draconis_c.h"

static uint64_t g_manager_handle;

// Plugin search paths survive manager shutdown, as in the C++ singleton.
static char** g_paths;
static size_t g_path_count;
static size_t g_path_capacity;
static int    g_paths_atexit;

static void free_paths(void) {
  for (size_t i = 0; i < g_path_count; ++i)
    free(g_paths[i]);
  free(g_paths);
  g_paths = NULL;
  g_path_count = 0;
  g_path_capacity = 0;
}

#ifdef _WIN32
static CRITICAL_SECTION g_lock; // Can be taken again by its owner.
static INIT_ONCE        g_lock_once = INIT_ONCE_STATIC_INIT;

static BOOL CALLBACK lock_init(PINIT_ONCE once, void* parameter, void** context) {
  (void)once, (void)parameter, (void)context;
  InitializeCriticalSection(&g_lock);
  return TRUE;
}

void drac_c_lock(void) {
  InitOnceExecuteOnce(&g_lock_once, lock_init, NULL, NULL);
  EnterCriticalSection(&g_lock);
}

void drac_c_unlock(void) { LeaveCriticalSection(&g_lock); }
#else
static pthread_mutex_t g_lock;
static pthread_once_t  g_lock_once = PTHREAD_ONCE_INIT;

static void lock_init(void) {
  pthread_mutexattr_t attr;
  pthread_mutexattr_init(&attr);
  pthread_mutexattr_settype(&attr, PTHREAD_MUTEX_RECURSIVE);
  pthread_mutex_init(&g_lock, &attr);
  pthread_mutexattr_destroy(&attr);
}

void drac_c_lock(void) {
  pthread_once(&g_lock_once, lock_init);
  pthread_mutex_lock(&g_lock);
}

void drac_c_unlock(void) {
  pthread_mutex_unlock(&g_lock);
}
#endif

uint64_t drac_c_global_get(void) { return g_manager_handle; }

uint64_t drac_c_path_count(void) { return (uint64_t)g_path_count; }

void drac_c_path_add(const uint8_t* data, size_t len) {
  if (!g_paths_atexit) {
    atexit(free_paths);
    g_paths_atexit = 1;
  }
  if (g_path_count == g_path_capacity) {
    size_t next = g_path_capacity == 0 ? 8 : g_path_capacity * 2;
    char** grown = (char**)realloc(g_paths, next * sizeof(char*));
    if (!grown)
      return;
    g_paths = grown;
    g_path_capacity = next;
  }
  char* copy = (char*)malloc(len + 1);
  if (!copy)
    return;
  if (len > 0 && data)
    memcpy(copy, data, len);
  copy[len] = '\0';
  g_paths[g_path_count++] = copy;
}

const char* drac_c_path_at(size_t index) {
  if (index >= g_path_count)
    return NULL;
  return g_paths[index];
}

void drac_c_global_set(uint64_t value) { g_manager_handle = value; }

uint64_t drac_c_ptr_new(uint64_t value) { return value; }

uint64_t drac_c_ptr_value(uint64_t value) { return value; }

uint64_t drac_c_alloc(size_t bytes) {
  if (bytes == 0)
    return 0;
  return (uint64_t)(uintptr_t)calloc(1, bytes);
}

uint64_t drac_c_dup(const uint8_t* data, size_t len) {
  char* out = (char*)malloc(len + 1);
  if (!out)
    return 0;
  if (len > 0 && data)
    memcpy(out, data, len);
  out[len] = '\0';
  return (uint64_t)(uintptr_t)out;
}

void drac_c_free(uint64_t addr) { free((void*)(uintptr_t)addr); }

void drac_c_free_os_info(uint64_t addr) {
  DracOSInfo* info = (DracOSInfo*)(uintptr_t)addr;
  if (!info)
    return;
  free(info->name);
  free(info->version);
  free(info->id);
  info->name = NULL;
  info->version = NULL;
  info->id = NULL;
}

static void free_disk_info_fields(DracDiskInfo* info) {
  free(info->name);
  free(info->mountPoint);
  free(info->filesystem);
  free(info->driveType);
  info->name = NULL;
  info->mountPoint = NULL;
  info->filesystem = NULL;
  info->driveType = NULL;
}

void drac_c_free_disk_info(uint64_t addr) {
  DracDiskInfo* info = (DracDiskInfo*)(uintptr_t)addr;
  if (!info)
    return;
  free_disk_info_fields(info);
}

void drac_c_free_disk_info_list(uint64_t addr) {
  DracDiskInfoList* list = (DracDiskInfoList*)(uintptr_t)addr;
  if (!list || !list->items)
    return;
  for (size_t i = 0; i < list->count; ++i)
    free_disk_info_fields(&list->items[i]);
  free(list->items);
  list->items = NULL;
  list->count = 0;
}

void drac_c_free_display_info_list(uint64_t addr) {
  DracDisplayInfoList* list = (DracDisplayInfoList*)(uintptr_t)addr;
  if (!list || !list->items)
    return;
  free(list->items);
  list->items = NULL;
  list->count = 0;
}

static void free_network_interface_fields(DracNetworkInterface* iface) {
  free(iface->name);
  free(iface->ipv4Address);
  free(iface->ipv6Address);
  free(iface->macAddress);
  iface->name = NULL;
  iface->ipv4Address = NULL;
  iface->ipv6Address = NULL;
  iface->macAddress = NULL;
}

void drac_c_free_network_interface(uint64_t addr) {
  DracNetworkInterface* iface = (DracNetworkInterface*)(uintptr_t)addr;
  if (!iface)
    return;
  free_network_interface_fields(iface);
}

void drac_c_free_network_interface_list(uint64_t addr) {
  DracNetworkInterfaceList* list = (DracNetworkInterfaceList*)(uintptr_t)addr;
  if (!list || !list->items)
    return;
  for (size_t i = 0; i < list->count; ++i)
    free_network_interface_fields(&list->items[i]);
  free(list->items);
  list->items = NULL;
  list->count = 0;
}

void drac_c_free_disk_items(uint64_t items_addr, size_t count) {
  DracDiskInfo* items = (DracDiskInfo*)(uintptr_t)items_addr;
  if (!items)
    return;
  for (size_t i = 0; i < count; ++i)
    free_disk_info_fields(&items[i]);
  free(items);
}

void drac_c_free_network_items(uint64_t items_addr, size_t count) {
  DracNetworkInterface* items = (DracNetworkInterface*)(uintptr_t)items_addr;
  if (!items)
    return;
  for (size_t i = 0; i < count; ++i)
    free_network_interface_fields(&items[i]);
  free(items);
}

static void free_plugin_info_fields(DracPluginInfo* item) {
  free(item->name);
  free(item->version);
  free(item->author);
  free(item->description);
  item->name = NULL;
  item->version = NULL;
  item->author = NULL;
  item->description = NULL;
}

void drac_c_free_plugin_info_items(uint64_t items_addr, size_t count) {
  DracPluginInfo* items = (DracPluginInfo*)(uintptr_t)items_addr;
  if (!items)
    return;
  for (size_t i = 0; i < count; ++i)
    free_plugin_info_fields(&items[i]);
  free(items);
}

void drac_c_free_plugin_info_list(uint64_t addr) {
  DracPluginInfoList* list = (DracPluginInfoList*)(uintptr_t)addr;
  if (!list || !list->items)
    return;
  for (size_t i = 0; i < list->count; ++i)
    free_plugin_info_fields(&list->items[i]);
  free(list->items);
  list->items = NULL;
  list->count = 0;
}

static void free_field_value(DracPluginFieldValue* value) {
  switch (value->type) {
    case DRAC_PLUGIN_FIELD_STRING:
      free(value->stringValue);
      value->stringValue = NULL;
      break;
    case DRAC_PLUGIN_FIELD_ARRAY:
      for (size_t i = 0; i < value->arrayValue.count; ++i)
        free_field_value(&value->arrayValue.items[i]);
      free(value->arrayValue.items);
      value->arrayValue.items = NULL;
      value->arrayValue.count = 0;
      break;
    case DRAC_PLUGIN_FIELD_OBJECT:
      for (size_t i = 0; i < value->objectValue.count; ++i) {
        free(value->objectValue.items[i].key);
        value->objectValue.items[i].key = NULL;
        free_field_value(&value->objectValue.items[i].value);
      }
      free(value->objectValue.items);
      value->objectValue.items = NULL;
      value->objectValue.count = 0;
      break;
    case DRAC_PLUGIN_FIELD_BOOL:
    case DRAC_PLUGIN_FIELD_I64:
    case DRAC_PLUGIN_FIELD_U64:
    case DRAC_PLUGIN_FIELD_F64:
      break;
  }
}

void drac_c_free_plugin_field_list(uint64_t addr) {
  DracPluginFieldList* list = (DracPluginFieldList*)(uintptr_t)addr;
  if (!list || !list->items)
    return;
  for (size_t i = 0; i < list->count; ++i) {
    free(list->items[i].key);
    list->items[i].key = NULL;
    free_field_value(&list->items[i].value);
  }
  free(list->items);
  list->items = NULL;
  list->count = 0;
}

void drac_c_set_field_bool(uint64_t items_addr, size_t index, uint64_t key_addr, bool value) {
  DracPluginField* items = (DracPluginField*)(uintptr_t)items_addr;
  char* key = (char*)(uintptr_t)key_addr;
  items[index].key = key;
  items[index].value.type = DRAC_PLUGIN_FIELD_BOOL;
  items[index].value.boolValue = value;
}

void drac_c_set_field_i64(uint64_t items_addr, size_t index, uint64_t key_addr, int64_t value) {
  DracPluginField* items = (DracPluginField*)(uintptr_t)items_addr;
  char* key = (char*)(uintptr_t)key_addr;
  items[index].key = key;
  items[index].value.type = DRAC_PLUGIN_FIELD_I64;
  items[index].value.i64Value = value;
}

void drac_c_set_field_u64(uint64_t items_addr, size_t index, uint64_t key_addr, uint64_t value) {
  DracPluginField* items = (DracPluginField*)(uintptr_t)items_addr;
  char* key = (char*)(uintptr_t)key_addr;
  items[index].key = key;
  items[index].value.type = DRAC_PLUGIN_FIELD_U64;
  items[index].value.u64Value = value;
}

void drac_c_set_field_f64(uint64_t items_addr, size_t index, uint64_t key_addr, double value) {
  DracPluginField* items = (DracPluginField*)(uintptr_t)items_addr;
  char* key = (char*)(uintptr_t)key_addr;
  items[index].key = key;
  items[index].value.type = DRAC_PLUGIN_FIELD_F64;
  items[index].value.f64Value = value;
}

void drac_c_set_field_string(uint64_t items_addr, size_t index, uint64_t key_addr, uint64_t value_addr) {
  DracPluginField* items = (DracPluginField*)(uintptr_t)items_addr;
  char* key = (char*)(uintptr_t)key_addr;
  char* value = (char*)(uintptr_t)value_addr;
  items[index].key = key;
  items[index].value.type = DRAC_PLUGIN_FIELD_STRING;
  items[index].value.stringValue = value;
}

void drac_c_set_field_array(uint64_t items_addr, size_t index, uint64_t key_addr, uint64_t values_addr, size_t count) {
  DracPluginField* items = (DracPluginField*)(uintptr_t)items_addr;
  char* key = (char*)(uintptr_t)key_addr;
  DracPluginFieldValue* values = (DracPluginFieldValue*)(uintptr_t)values_addr;
  items[index].key = key;
  items[index].value.type = DRAC_PLUGIN_FIELD_ARRAY;
  items[index].value.arrayValue.items = values;
  items[index].value.arrayValue.count = count;
}

void drac_c_set_field_object(uint64_t items_addr, size_t index, uint64_t key_addr, uint64_t fields_addr, size_t count) {
  DracPluginField* items = (DracPluginField*)(uintptr_t)items_addr;
  char* key = (char*)(uintptr_t)key_addr;
  DracPluginField* fields = (DracPluginField*)(uintptr_t)fields_addr;
  items[index].key = key;
  items[index].value.type = DRAC_PLUGIN_FIELD_OBJECT;
  items[index].value.objectValue.items = fields;
  items[index].value.objectValue.count = count;
}

void drac_c_value_bool(uint64_t value_addr, bool value) {
  DracPluginFieldValue* v = (DracPluginFieldValue*)(uintptr_t)value_addr;
  v->type = DRAC_PLUGIN_FIELD_BOOL;
  v->boolValue = value;
}

void drac_c_value_i64(uint64_t value_addr, int64_t value) {
  DracPluginFieldValue* v = (DracPluginFieldValue*)(uintptr_t)value_addr;
  v->type = DRAC_PLUGIN_FIELD_I64;
  v->i64Value = value;
}

void drac_c_value_u64(uint64_t value_addr, uint64_t value) {
  DracPluginFieldValue* v = (DracPluginFieldValue*)(uintptr_t)value_addr;
  v->type = DRAC_PLUGIN_FIELD_U64;
  v->u64Value = value;
}

void drac_c_value_f64(uint64_t value_addr, double value) {
  DracPluginFieldValue* v = (DracPluginFieldValue*)(uintptr_t)value_addr;
  v->type = DRAC_PLUGIN_FIELD_F64;
  v->f64Value = value;
}

void drac_c_value_string(uint64_t value_addr, uint64_t string_addr) {
  DracPluginFieldValue* v = (DracPluginFieldValue*)(uintptr_t)value_addr;
  v->type = DRAC_PLUGIN_FIELD_STRING;
  v->stringValue = (char*)(uintptr_t)string_addr;
}

void drac_c_value_array(uint64_t value_addr, uint64_t items_addr, size_t count) {
  DracPluginFieldValue* v = (DracPluginFieldValue*)(uintptr_t)value_addr;
  v->type = DRAC_PLUGIN_FIELD_ARRAY;
  v->arrayValue.items = (DracPluginFieldValue*)(uintptr_t)items_addr;
  v->arrayValue.count = count;
}

void drac_c_value_object(uint64_t value_addr, uint64_t items_addr, size_t count) {
  DracPluginFieldValue* v = (DracPluginFieldValue*)(uintptr_t)value_addr;
  v->type = DRAC_PLUGIN_FIELD_OBJECT;
  v->objectValue.items = (DracPluginField*)(uintptr_t)items_addr;
  v->objectValue.count = count;
}

void drac_c_free_values(uint64_t values_addr, size_t count) {
  DracPluginFieldValue* values = (DracPluginFieldValue*)(uintptr_t)values_addr;
  if (!values)
    return;
  for (size_t i = 0; i < count; ++i)
    free_field_value(&values[i]);
  free(values);
}

void drac_c_free_fields(uint64_t items_addr, size_t count) {
  DracPluginField* items = (DracPluginField*)(uintptr_t)items_addr;
  if (!items)
    return;
  for (size_t i = 0; i < count; ++i) {
    free(items[i].key);
    free_field_value(&items[i].value);
  }
  free(items);
}
