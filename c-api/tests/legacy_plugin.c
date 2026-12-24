// Port of tests/legacy_plugin.cpp: an old plugin that the loader must reject
// before invoking any factory.
#ifdef _WIN32
  #define EXPORT __declspec(dllexport)
#else
  #define EXPORT __attribute__((visibility("default")))
#endif

EXPORT void* CreatePlugin(void) {
  return 0;
}

EXPORT void DestroyPlugin(void* plugin) {
  (void)plugin;
}
