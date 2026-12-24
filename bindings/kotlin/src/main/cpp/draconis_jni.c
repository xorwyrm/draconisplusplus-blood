#include <jni.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "draconis_c.h"

static void throw_on_error(JNIEnv* env, DracErrorCode code, const char* context) {
    if (code == DRAC_SUCCESS)
        return;
    jclass ex_class = (*env)->FindClass(env, "java/lang/RuntimeException");
    if (!ex_class)
        return;
    char msg[256];
    snprintf(msg, sizeof(msg), "%s failed with code %d", context, (int)code);
    (*env)->ThrowNew(env, ex_class, msg);
}

static jstring to_jstring(JNIEnv* env, const char* cstr) {
    if (!cstr)
        return NULL;
    return (*env)->NewStringUTF(env, cstr);
}

static jobject plugin_field_value_to_java(JNIEnv* env, const DracPluginFieldValue* value) {
    switch (value->type) {
      case DRAC_PLUGIN_FIELD_BOOL: {
        jclass    cls  = (*env)->FindClass(env, "java/lang/Boolean");
        jmethodID ctor = (*env)->GetMethodID(env, cls, "<init>", "(Z)V");
        return (*env)->NewObject(env, cls, ctor, (jboolean)(value->boolValue ? JNI_TRUE : JNI_FALSE));
      }
      case DRAC_PLUGIN_FIELD_I64: {
        jclass    cls  = (*env)->FindClass(env, "java/lang/Long");
        jmethodID ctor = (*env)->GetMethodID(env, cls, "<init>", "(J)V");
        return (*env)->NewObject(env, cls, ctor, (jlong)value->i64Value);
      }
      case DRAC_PLUGIN_FIELD_U64: {
        jclass    cls  = (*env)->FindClass(env, "java/lang/Long");
        jmethodID ctor = (*env)->GetMethodID(env, cls, "<init>", "(J)V");
        return (*env)->NewObject(env, cls, ctor, (jlong)value->u64Value);
      }
      case DRAC_PLUGIN_FIELD_F64: {
        jclass    cls  = (*env)->FindClass(env, "java/lang/Double");
        jmethodID ctor = (*env)->GetMethodID(env, cls, "<init>", "(D)V");
        return (*env)->NewObject(env, cls, ctor, (jdouble)value->f64Value);
      }
      case DRAC_PLUGIN_FIELD_STRING:
        return to_jstring(env, value->stringValue);
      case DRAC_PLUGIN_FIELD_ARRAY: {
        jclass    list_class = (*env)->FindClass(env, "java/util/ArrayList");
        jmethodID ctor       = (*env)->GetMethodID(env, list_class, "<init>", "()V");
        jmethodID add        = (*env)->GetMethodID(env, list_class, "add", "(Ljava/lang/Object;)Z");
        jobject   list       = (*env)->NewObject(env, list_class, ctor);
        for (size_t i = 0; i < value->arrayValue.count; ++i) {
            jobject item = plugin_field_value_to_java(env, &value->arrayValue.items[i]);
            (*env)->CallBooleanMethod(env, list, add, item);
        }
        return list;
      }
      case DRAC_PLUGIN_FIELD_OBJECT: {
        jclass    map_class = (*env)->FindClass(env, "java/util/HashMap");
        jmethodID ctor      = (*env)->GetMethodID(env, map_class, "<init>", "()V");
        jmethodID put       = (*env)->GetMethodID(env, map_class, "put", "(Ljava/lang/Object;Ljava/lang/Object;)Ljava/lang/Object;");
        jobject   map       = (*env)->NewObject(env, map_class, ctor);
        for (size_t i = 0; i < value->objectValue.count; ++i) {
            const DracPluginField* field = &value->objectValue.items[i];
            jstring key = to_jstring(env, field->key);
            jobject val = plugin_field_value_to_java(env, &field->value);
            (*env)->CallObjectMethod(env, map, put, key, val);
            (*env)->DeleteLocalRef(env, key);
        }
        return map;
      }
      default:
        return NULL;
    }
}

typedef DracErrorCode (*CacheStringFunc)(DracCacheManager*, char**);

static jstring get_string_result(JNIEnv* env, DracCacheManager* mgr, CacheStringFunc func, const char* context) {
    char*         out  = NULL;
    DracErrorCode code = func(mgr, &out);
    throw_on_error(env, code, context);
    if ((*env)->ExceptionCheck(env)) {
        if (out)
            DracFreeString(out);
        return NULL;
    }
    jstring jstr = to_jstring(env, out);
    if (out)
        DracFreeString(out);
    return jstr;
}

static DracCacheManager* cache_from_handle(jlong handle) {
    return (DracCacheManager*)(intptr_t)handle;
}

static DracPlugin* plugin_from_handle(jlong handle) {
    return (DracPlugin*)(intptr_t)handle;
}

static jlong to_handle(const void* ptr) {
    return (jlong)(intptr_t)ptr;
}

JNIEXPORT jlong JNICALL Java_draconis_CacheManager_nativeCreateManager(JNIEnv* env, jobject obj) {
    (void)env;
    (void)obj;
    DracCacheManager* mgr = DracCreateCacheManager();
    return to_handle(mgr);
}

JNIEXPORT void JNICALL Java_draconis_CacheManager_nativeDestroyManager(JNIEnv* env, jobject obj, jlong handle) {
    (void)env;
    (void)obj;
    DracCacheManager* mgr = cache_from_handle(handle);
    if (mgr)
        DracDestroyCacheManager(mgr);
}

JNIEXPORT jlong JNICALL Java_draconis_CacheManager_nativeGetUptime(JNIEnv* env, jclass cls) {
    (void)env;
    (void)cls;
    return (jlong)DracGetUptime();
}

JNIEXPORT jlongArray JNICALL Java_draconis_CacheManager_nativeGetMemInfo(JNIEnv* env, jobject obj, jlong handle) {
    (void)obj;
    DracCacheManager* mgr = cache_from_handle(handle);
    DracResourceUsage usage = {0};
    DracErrorCode     code  = DracGetMemInfo(mgr, &usage);
    throw_on_error(env, code, "DracGetMemInfo");
    if ((*env)->ExceptionCheck(env))
        return NULL;

    jlongArray arr     = (*env)->NewLongArray(env, 2);
    jlong      vals[2] = {
        (jlong)usage.usedBytes,
        (jlong)usage.totalBytes,
    };
    (*env)->SetLongArrayRegion(env, arr, 0, 2, vals);
    return arr;
}

JNIEXPORT jintArray JNICALL Java_draconis_CacheManager_nativeGetCpuCores(JNIEnv* env, jobject obj, jlong handle) {
    (void)obj;
    DracCacheManager* mgr = cache_from_handle(handle);
    DracCPUCores cores = {0};
    DracErrorCode code = DracGetCpuCores(mgr, &cores);
    throw_on_error(env, code, "DracGetCpuCores");
    if ((*env)->ExceptionCheck(env))
        return NULL;

    jintArray arr     = (*env)->NewIntArray(env, 2);
    jint      vals[2] = {
        (jint)cores.physical,
        (jint)cores.logical,
    };
    (*env)->SetIntArrayRegion(env, arr, 0, 2, vals);
    return arr;
}

JNIEXPORT jobjectArray JNICALL Java_draconis_CacheManager_nativeGetOperatingSystem(JNIEnv* env, jobject obj, jlong handle) {
    (void)obj;
    DracCacheManager* mgr = cache_from_handle(handle);
    DracOSInfo info = {0};
    DracErrorCode code = DracGetOperatingSystem(mgr, &info);
    throw_on_error(env, code, "DracGetOperatingSystem");
    if ((*env)->ExceptionCheck(env))
        return NULL;

    jclass       string_class = (*env)->FindClass(env, "java/lang/String");
    jobjectArray arr          = (*env)->NewObjectArray(env, 3, string_class, NULL);

    if (info.name)
        (*env)->SetObjectArrayElement(env, arr, 0, (*env)->NewStringUTF(env, info.name));
    if (info.version)
        (*env)->SetObjectArrayElement(env, arr, 1, (*env)->NewStringUTF(env, info.version));
    if (info.id)
        (*env)->SetObjectArrayElement(env, arr, 2, (*env)->NewStringUTF(env, info.id));

    DracFreeOSInfo(&info);
    return arr;
}

JNIEXPORT jstring JNICALL Java_draconis_CacheManager_nativeGetDesktopEnvironment(JNIEnv* env, jobject obj, jlong handle) {
    (void)obj;
    return get_string_result(env, cache_from_handle(handle), DracGetDesktopEnvironment, "DracGetDesktopEnvironment");
}

JNIEXPORT jstring JNICALL Java_draconis_CacheManager_nativeGetWindowManager(JNIEnv* env, jobject obj, jlong handle) {
    (void)obj;
    return get_string_result(env, cache_from_handle(handle), DracGetWindowManager, "DracGetWindowManager");
}

JNIEXPORT jstring JNICALL Java_draconis_CacheManager_nativeGetShell(JNIEnv* env, jobject obj, jlong handle) {
    (void)obj;
    return get_string_result(env, cache_from_handle(handle), DracGetShell, "DracGetShell");
}

JNIEXPORT jstring JNICALL Java_draconis_CacheManager_nativeGetHost(JNIEnv* env, jobject obj, jlong handle) {
    (void)obj;
    return get_string_result(env, cache_from_handle(handle), DracGetHost, "DracGetHost");
}

JNIEXPORT jstring JNICALL Java_draconis_CacheManager_nativeGetCPUModel(JNIEnv* env, jobject obj, jlong handle) {
    (void)obj;
    return get_string_result(env, cache_from_handle(handle), DracGetCPUModel, "DracGetCPUModel");
}

JNIEXPORT jstring JNICALL Java_draconis_CacheManager_nativeGetGPUModel(JNIEnv* env, jobject obj, jlong handle) {
    (void)obj;
    return get_string_result(env, cache_from_handle(handle), DracGetGPUModel, "DracGetGPUModel");
}

JNIEXPORT jstring JNICALL Java_draconis_CacheManager_nativeGetKernelVersion(JNIEnv* env, jobject obj, jlong handle) {
    (void)obj;
    return get_string_result(env, cache_from_handle(handle), DracGetKernelVersion, "DracGetKernelVersion");
}

JNIEXPORT jlongArray JNICALL Java_draconis_CacheManager_nativeGetDiskUsage(JNIEnv* env, jobject obj, jlong handle) {
    (void)obj;
    DracCacheManager* mgr = cache_from_handle(handle);
    DracResourceUsage usage = {0};
    DracErrorCode code = DracGetDiskUsage(mgr, &usage);
    throw_on_error(env, code, "DracGetDiskUsage");
    if ((*env)->ExceptionCheck(env))
        return NULL;

    jlongArray arr     = (*env)->NewLongArray(env, 2);
    jlong      vals[2] = { (jlong)usage.usedBytes, (jlong)usage.totalBytes };
    (*env)->SetLongArrayRegion(env, arr, 0, 2, vals);
    return arr;
}

JNIEXPORT jobjectArray JNICALL Java_draconis_CacheManager_nativeGetDisks(JNIEnv* env, jobject obj, jlong handle) {
    (void)obj;
    DracCacheManager* mgr = cache_from_handle(handle);
    DracDiskInfoList list = {0};
    DracErrorCode code = DracGetDisks(mgr, &list);
    throw_on_error(env, code, "DracGetDisks");
    if ((*env)->ExceptionCheck(env))
        return NULL;

    jclass    disk_class = (*env)->FindClass(env, "draconis/DiskInfo");
    jmethodID ctor       = (*env)->GetMethodID(
        env, disk_class, "<init>", "(Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;JJZ)V"
    );
    jobjectArray arr = (*env)->NewObjectArray(env, (jsize)list.count, disk_class, NULL);

    for (size_t i = 0; i < list.count; ++i) {
        const DracDiskInfo* disk = &list.items[i];
        jobject obj_disk = (*env)->NewObject(
            env, disk_class, ctor, to_jstring(env, disk->name), to_jstring(env, disk->mountPoint),
            to_jstring(env, disk->filesystem), to_jstring(env, disk->driveType),
            (jlong)disk->totalBytes, (jlong)disk->usedBytes,
            (jboolean)(disk->isSystemDrive ? JNI_TRUE : JNI_FALSE)
        );
        (*env)->SetObjectArrayElement(env, arr, (jsize)i, obj_disk);
    }

    DracFreeDiskInfoList(&list);
    return arr;
}

JNIEXPORT jobject JNICALL Java_draconis_CacheManager_nativeGetSystemDisk(JNIEnv* env, jobject obj, jlong handle) {
    (void)obj;
    DracCacheManager* mgr = cache_from_handle(handle);
    DracDiskInfo disk = {0};
    DracErrorCode code = DracGetSystemDisk(mgr, &disk);
    throw_on_error(env, code, "DracGetSystemDisk");
    if ((*env)->ExceptionCheck(env))
        return NULL;

    jclass    disk_class = (*env)->FindClass(env, "draconis/DiskInfo");
    jmethodID ctor       = (*env)->GetMethodID(
        env, disk_class, "<init>", "(Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;JJZ)V"
    );
    jobject obj_disk = (*env)->NewObject(
        env, disk_class, ctor, to_jstring(env, disk.name), to_jstring(env, disk.mountPoint),
        to_jstring(env, disk.filesystem), to_jstring(env, disk.driveType),
        (jlong)disk.totalBytes, (jlong)disk.usedBytes,
        (jboolean)(disk.isSystemDrive ? JNI_TRUE : JNI_FALSE)
    );
    DracFreeDiskInfo(&disk);
    return obj_disk;
}

JNIEXPORT jobjectArray JNICALL Java_draconis_CacheManager_nativeGetOutputs(JNIEnv* env, jobject obj, jlong handle) {
    (void)obj;
    DracCacheManager* mgr = cache_from_handle(handle);
    DracDisplayInfoList list = {0};
    DracErrorCode code = DracGetOutputs(mgr, &list);
    throw_on_error(env, code, "DracGetOutputs");
    if ((*env)->ExceptionCheck(env))
        return NULL;

    jclass    display_class = (*env)->FindClass(env, "draconis/DisplayInfo");
    jmethodID ctor          = (*env)->GetMethodID(env, display_class, "<init>", "(JJJDZ)V");
    jobjectArray arr        = (*env)->NewObjectArray(env, (jsize)list.count, display_class, NULL);

    for (size_t i = 0; i < list.count; ++i) {
        const DracDisplayInfo* display = &list.items[i];
        jobject obj_display = (*env)->NewObject(
            env, display_class, ctor, (jlong)display->id, (jlong)display->width,
            (jlong)display->height, (jdouble)display->refreshRate,
            (jboolean)(display->isPrimary ? JNI_TRUE : JNI_FALSE)
        );
        (*env)->SetObjectArrayElement(env, arr, (jsize)i, obj_display);
    }

    DracFreeDisplayInfoList(&list);
    return arr;
}

JNIEXPORT jobject JNICALL Java_draconis_CacheManager_nativeGetPrimaryOutput(JNIEnv* env, jobject obj, jlong handle) {
    (void)obj;
    DracCacheManager* mgr = cache_from_handle(handle);
    DracDisplayInfo display = {0};
    DracErrorCode code = DracGetPrimaryOutput(mgr, &display);
    throw_on_error(env, code, "DracGetPrimaryOutput");
    if ((*env)->ExceptionCheck(env))
        return NULL;

    jclass    display_class = (*env)->FindClass(env, "draconis/DisplayInfo");
    jmethodID ctor          = (*env)->GetMethodID(env, display_class, "<init>", "(JJJDZ)V");
    return (*env)->NewObject(
        env, display_class, ctor, (jlong)display.id, (jlong)display.width,
        (jlong)display.height, (jdouble)display.refreshRate,
        (jboolean)(display.isPrimary ? JNI_TRUE : JNI_FALSE)
    );
}

JNIEXPORT jobjectArray JNICALL Java_draconis_CacheManager_nativeGetNetworkInterfaces(JNIEnv* env, jobject obj, jlong handle) {
    (void)obj;
    DracCacheManager* mgr = cache_from_handle(handle);
    DracNetworkInterfaceList list = {0};
    DracErrorCode code = DracGetNetworkInterfaces(mgr, &list);
    throw_on_error(env, code, "DracGetNetworkInterfaces");
    if ((*env)->ExceptionCheck(env))
        return NULL;

    jclass    iface_class = (*env)->FindClass(env, "draconis/NetworkInterface");
    jmethodID ctor        = (*env)->GetMethodID(
        env, iface_class, "<init>", "(Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;ZZ)V"
    );
    jobjectArray arr = (*env)->NewObjectArray(env, (jsize)list.count, iface_class, NULL);

    for (size_t i = 0; i < list.count; ++i) {
        const DracNetworkInterface* iface = &list.items[i];
        jobject obj_iface = (*env)->NewObject(
            env, iface_class, ctor, to_jstring(env, iface->name), to_jstring(env, iface->ipv4Address),
            to_jstring(env, iface->ipv6Address), to_jstring(env, iface->macAddress),
            (jboolean)(iface->isUp ? JNI_TRUE : JNI_FALSE),
            (jboolean)(iface->isLoopback ? JNI_TRUE : JNI_FALSE)
        );
        (*env)->SetObjectArrayElement(env, arr, (jsize)i, obj_iface);
    }

    DracFreeNetworkInterfaceList(&list);
    return arr;
}

JNIEXPORT jobject JNICALL Java_draconis_CacheManager_nativeGetPrimaryNetworkInterface(JNIEnv* env, jobject obj, jlong handle) {
    (void)obj;
    DracCacheManager* mgr = cache_from_handle(handle);
    DracNetworkInterface iface = {0};
    DracErrorCode code = DracGetPrimaryNetworkInterface(mgr, &iface);
    throw_on_error(env, code, "DracGetPrimaryNetworkInterface");
    if ((*env)->ExceptionCheck(env))
        return NULL;

    jclass    iface_class = (*env)->FindClass(env, "draconis/NetworkInterface");
    jmethodID ctor        = (*env)->GetMethodID(
        env, iface_class, "<init>", "(Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;ZZ)V"
    );
    jobject obj_iface = (*env)->NewObject(
        env, iface_class, ctor, to_jstring(env, iface.name), to_jstring(env, iface.ipv4Address),
        to_jstring(env, iface.ipv6Address), to_jstring(env, iface.macAddress),
        (jboolean)(iface.isUp ? JNI_TRUE : JNI_FALSE),
        (jboolean)(iface.isLoopback ? JNI_TRUE : JNI_FALSE)
    );
    DracFreeNetworkInterface(&iface);
    return obj_iface;
}

JNIEXPORT jlongArray JNICALL Java_draconis_CacheManager_nativeGetBatteryInfo(JNIEnv* env, jobject obj, jlong handle) {
    (void)obj;
    DracCacheManager* mgr = cache_from_handle(handle);
    DracBattery bat = {0};
    DracErrorCode code = DracGetBatteryInfo(mgr, &bat);
    throw_on_error(env, code, "DracGetBatteryInfo");
    if ((*env)->ExceptionCheck(env))
        return NULL;

    jlongArray arr     = (*env)->NewLongArray(env, 3);
    jlong      vals[3] = {
        (jlong)bat.status,
        (jlong)bat.percentage,
        (jlong)bat.timeRemainingSecs,
    };
    (*env)->SetLongArrayRegion(env, arr, 0, 3, vals);
    return arr;
}

JNIEXPORT jlong JNICALL Java_draconis_PluginSystem_nativeInitStaticPlugins(JNIEnv* env, jclass cls) {
    (void)env;
    (void)cls;
    return (jlong)DracInitStaticPlugins();
}

JNIEXPORT void JNICALL Java_draconis_PluginSystem_nativeInitPluginManager(JNIEnv* env, jclass cls) {
    (void)env;
    (void)cls;
    DracInitPluginManager();
}

JNIEXPORT void JNICALL Java_draconis_PluginSystem_nativeShutdownPluginManager(JNIEnv* env, jclass cls) {
    (void)env;
    (void)cls;
    DracShutdownPluginManager();
}

JNIEXPORT jlong JNICALL Java_draconis_Plugin_nativeLoad(JNIEnv* env, jclass cls, jstring name) {
    (void)cls;
    if (!name)
        return 0;
    const char* cname = (*env)->GetStringUTFChars(env, name, NULL);
    if (!cname)
        return 0;
    DracPlugin* plugin = DracLoadPlugin(cname);
    (*env)->ReleaseStringUTFChars(env, name, cname);
    return to_handle(plugin);
}

JNIEXPORT void JNICALL Java_draconis_Plugin_nativeUnload(JNIEnv* env, jobject obj, jlong handle) {
    (void)env;
    (void)obj;
    DracPlugin* plugin = plugin_from_handle(handle);
    if (plugin)
        DracUnloadPlugin(plugin);
}

JNIEXPORT jint JNICALL Java_draconis_Plugin_nativeInitialize(JNIEnv* env, jobject obj, jlong plugin_handle, jlong cache_handle) {
    (void)env;
    (void)obj;
    DracPlugin*       plugin = plugin_from_handle(plugin_handle);
    DracCacheManager* cache  = cache_from_handle(cache_handle);
    if (!plugin || !cache)
        return DRAC_ERROR_INVALID_ARGUMENT;
    return (jint)DracPluginInitialize(plugin, cache);
}

JNIEXPORT jboolean JNICALL Java_draconis_Plugin_nativeIsEnabled(JNIEnv* env, jobject obj, jlong handle) {
    (void)env;
    (void)obj;
    DracPlugin* plugin = plugin_from_handle(handle);
    if (!plugin)
        return JNI_FALSE;
    return DracPluginIsEnabled(plugin) ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jboolean JNICALL Java_draconis_Plugin_nativeIsReady(JNIEnv* env, jobject obj, jlong handle) {
    (void)env;
    (void)obj;
    DracPlugin* plugin = plugin_from_handle(handle);
    if (!plugin)
        return JNI_FALSE;
    return DracPluginIsReady(plugin) ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jint JNICALL Java_draconis_Plugin_nativeCollectData(JNIEnv* env, jobject obj, jlong plugin_handle, jlong cache_handle) {
    (void)env;
    (void)obj;
    DracPlugin*       plugin = plugin_from_handle(plugin_handle);
    DracCacheManager* cache  = cache_from_handle(cache_handle);
    if (!plugin || !cache)
        return DRAC_ERROR_INVALID_ARGUMENT;
    return (jint)DracPluginCollectData(plugin, cache);
}

JNIEXPORT jobject JNICALL Java_draconis_Plugin_nativeGetFields(JNIEnv* env, jobject obj, jlong handle) {
    (void)obj;
    DracPlugin* plugin = plugin_from_handle(handle);
    if (!plugin)
        return NULL;
    DracPluginFieldList fields = DracPluginGetFields(plugin);
    if (!fields.items || fields.count == 0) {
        DracFreePluginFieldList(&fields);
        jclass    map_class = (*env)->FindClass(env, "java/util/HashMap");
        jmethodID ctor      = (*env)->GetMethodID(env, map_class, "<init>", "()V");
        return (*env)->NewObject(env, map_class, ctor);
    }

    jclass    map_class = (*env)->FindClass(env, "java/util/HashMap");
    jmethodID map_ctor  = (*env)->GetMethodID(env, map_class, "<init>", "()V");
    jmethodID put       = (*env)->GetMethodID(env, map_class, "put", "(Ljava/lang/Object;Ljava/lang/Object;)Ljava/lang/Object;");
    jobject   map       = (*env)->NewObject(env, map_class, map_ctor);

    for (size_t i = 0; i < fields.count; ++i) {
        const DracPluginField* field = &fields.items[i];
        jstring key   = field->key ? to_jstring(env, field->key) : NULL;
        jobject value = plugin_field_value_to_java(env, &field->value);
        if (key && value)
            (*env)->CallObjectMethod(env, map, put, key, value);
    }

    DracFreePluginFieldList(&fields);
    return map;
}

JNIEXPORT jstring JNICALL Java_draconis_Plugin_nativeGetLastError(JNIEnv* env, jobject obj, jlong handle) {
    (void)obj;
    DracPlugin* plugin = plugin_from_handle(handle);
    if (!plugin)
        return NULL;
    char* err = DracPluginGetLastError(plugin);
    if (!err)
        return NULL;
    jstring result = to_jstring(env, err);
    DracFreeString(err);
    return result;
}

JNIEXPORT void JNICALL Java_draconis_PluginSystem_nativeAddPluginSearchPath(JNIEnv* env, jclass cls, jstring path) {
    (void)cls;
    if (!path)
        return;
    const char* cpath = (*env)->GetStringUTFChars(env, path, NULL);
    if (!cpath)
        return;
    DracAddPluginSearchPath(cpath);
    (*env)->ReleaseStringUTFChars(env, path, cpath);
}

JNIEXPORT jlong JNICALL Java_draconis_Plugin_nativeLoadFromPath(JNIEnv* env, jclass cls, jstring path) {
    (void)cls;
    if (!path)
        return 0;
    const char* cpath = (*env)->GetStringUTFChars(env, path, NULL);
    if (!cpath)
        return 0;
    DracPlugin* plugin = DracLoadPluginFromPath(cpath);
    (*env)->ReleaseStringUTFChars(env, path, cpath);
    return to_handle(plugin);
}
