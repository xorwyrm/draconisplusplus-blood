"""Python bindings for draconis++ system information library"""

from __future__ import annotations

import ctypes
import ctypes.util
import enum
import os
from typing import Any, Dict, List, Optional

_DRAC_SUCCESS = 255


def _find_library() -> str:
    lib_dir = os.environ.get("DRACONIS_LIB_DIR")
    if lib_dir is None:
        here = os.path.dirname(os.path.abspath(__file__))
        repo_root = os.path.abspath(os.path.join(here, "..", "..", "..", ".."))
        lib_dir = os.path.join(repo_root, "out", "lib")
    names = ("libdraconis_c.so", "libdraconis_c.dylib", "draconis_c.dll")
    for name in names:
        candidate = os.path.join(lib_dir, name)
        if os.path.exists(candidate):
            return candidate
    found = ctypes.util.find_library("draconis_c")
    if found:
        return found
    return os.path.join(lib_dir, names[0])


class _DracResourceUsage(ctypes.Structure):
    _fields_ = [("usedBytes", ctypes.c_uint64), ("totalBytes", ctypes.c_uint64)]


class _DracCPUCores(ctypes.Structure):
    _fields_ = [("physical", ctypes.c_size_t), ("logical", ctypes.c_size_t)]


class _DracOSInfo(ctypes.Structure):
    _fields_ = [
        ("name", ctypes.c_char_p),
        ("version", ctypes.c_char_p),
        ("id", ctypes.c_char_p),
    ]


class _DracDiskInfo(ctypes.Structure):
    _fields_ = [
        ("name", ctypes.c_char_p),
        ("mountPoint", ctypes.c_char_p),
        ("filesystem", ctypes.c_char_p),
        ("driveType", ctypes.c_char_p),
        ("totalBytes", ctypes.c_uint64),
        ("usedBytes", ctypes.c_uint64),
        ("isSystemDrive", ctypes.c_bool),
    ]


class _DracDiskInfoList(ctypes.Structure):
    _fields_ = [
        ("items", ctypes.POINTER(_DracDiskInfo)),
        ("count", ctypes.c_size_t),
    ]


class _DracDisplayInfo(ctypes.Structure):
    _fields_ = [
        ("id", ctypes.c_uint64),
        ("width", ctypes.c_uint64),
        ("height", ctypes.c_uint64),
        ("refreshRate", ctypes.c_double),
        ("isPrimary", ctypes.c_bool),
    ]


class _DracDisplayInfoList(ctypes.Structure):
    _fields_ = [
        ("items", ctypes.POINTER(_DracDisplayInfo)),
        ("count", ctypes.c_size_t),
    ]


class _DracNetworkInterface(ctypes.Structure):
    _fields_ = [
        ("name", ctypes.c_char_p),
        ("ipv4Address", ctypes.c_char_p),
        ("ipv6Address", ctypes.c_char_p),
        ("macAddress", ctypes.c_char_p),
        ("isUp", ctypes.c_bool),
        ("isLoopback", ctypes.c_bool),
    ]


class _DracNetworkInterfaceList(ctypes.Structure):
    _fields_ = [
        ("items", ctypes.POINTER(_DracNetworkInterface)),
        ("count", ctypes.c_size_t),
    ]


class _DracBattery(ctypes.Structure):
    _fields_ = [
        ("status", ctypes.c_int),
        ("percentage", ctypes.c_uint8),
        ("timeRemainingSecs", ctypes.c_int64),
    ]


class _DracPluginFieldValue(ctypes.Structure):
    pass


class _DracPluginField(ctypes.Structure):
    pass


class _DracPluginFieldValueArray(ctypes.Structure):
    _fields_ = [
        ("items", ctypes.POINTER(_DracPluginFieldValue)),
        ("count", ctypes.c_size_t),
    ]


class _DracPluginFieldValueObject(ctypes.Structure):
    _fields_ = [
        ("items", ctypes.POINTER(_DracPluginField)),
        ("count", ctypes.c_size_t),
    ]


class _DracPluginFieldValueUnion(ctypes.Union):
    _fields_ = [
        ("boolValue", ctypes.c_bool),
        ("i64Value", ctypes.c_int64),
        ("u64Value", ctypes.c_uint64),
        ("f64Value", ctypes.c_double),
        ("stringValue", ctypes.c_char_p),
        ("arrayValue", _DracPluginFieldValueArray),
        ("objectValue", _DracPluginFieldValueObject),
    ]


_DracPluginFieldValue._fields_ = [
    ("type", ctypes.c_int),
    ("value", _DracPluginFieldValueUnion),
]
_DracPluginField._fields_ = [
    ("key", ctypes.c_char_p),
    ("value", _DracPluginFieldValue),
]


class _DracPluginFieldList(ctypes.Structure):
    _fields_ = [
        ("items", ctypes.POINTER(_DracPluginField)),
        ("count", ctypes.c_size_t),
    ]


_lib = ctypes.PyDLL(_find_library())

_cache_string_getter = ctypes.POINTER(ctypes.c_void_p)

_lib.DracCreateCacheManager.argtypes = []
_lib.DracCreateCacheManager.restype = ctypes.c_void_p
_lib.DracDestroyCacheManager.argtypes = [ctypes.c_void_p]
_lib.DracDestroyCacheManager.restype = None
_lib.DracFreeString.argtypes = [ctypes.c_void_p]
_lib.DracFreeString.restype = None
_lib.DracFreeOSInfo.argtypes = [ctypes.POINTER(_DracOSInfo)]
_lib.DracFreeOSInfo.restype = None
_lib.DracFreeDiskInfo.argtypes = [ctypes.POINTER(_DracDiskInfo)]
_lib.DracFreeDiskInfo.restype = None
_lib.DracFreeDiskInfoList.argtypes = [ctypes.POINTER(_DracDiskInfoList)]
_lib.DracFreeDiskInfoList.restype = None
_lib.DracFreeDisplayInfoList.argtypes = [ctypes.POINTER(_DracDisplayInfoList)]
_lib.DracFreeDisplayInfoList.restype = None
_lib.DracFreeNetworkInterface.argtypes = [ctypes.POINTER(_DracNetworkInterface)]
_lib.DracFreeNetworkInterface.restype = None
_lib.DracFreeNetworkInterfaceList.argtypes = [ctypes.POINTER(_DracNetworkInterfaceList)]
_lib.DracFreeNetworkInterfaceList.restype = None

_lib.DracGetUptime.argtypes = []
_lib.DracGetUptime.restype = ctypes.c_uint64
_lib.DracGetMemInfo.argtypes = [ctypes.c_void_p, ctypes.POINTER(_DracResourceUsage)]
_lib.DracGetMemInfo.restype = ctypes.c_int
_lib.DracGetCpuCores.argtypes = [ctypes.c_void_p, ctypes.POINTER(_DracCPUCores)]
_lib.DracGetCpuCores.restype = ctypes.c_int
_lib.DracGetOperatingSystem.argtypes = [ctypes.c_void_p, ctypes.POINTER(_DracOSInfo)]
_lib.DracGetOperatingSystem.restype = ctypes.c_int
for _name in (
    "DracGetDesktopEnvironment",
    "DracGetWindowManager",
    "DracGetShell",
    "DracGetHost",
    "DracGetCPUModel",
    "DracGetGPUModel",
    "DracGetKernelVersion",
):
    _func = getattr(_lib, _name)
    _func.argtypes = [ctypes.c_void_p, _cache_string_getter]
    _func.restype = ctypes.c_int
_lib.DracGetDiskUsage.argtypes = [ctypes.c_void_p, ctypes.POINTER(_DracResourceUsage)]
_lib.DracGetDiskUsage.restype = ctypes.c_int
_lib.DracGetDisks.argtypes = [ctypes.c_void_p, ctypes.POINTER(_DracDiskInfoList)]
_lib.DracGetDisks.restype = ctypes.c_int
_lib.DracGetSystemDisk.argtypes = [ctypes.c_void_p, ctypes.POINTER(_DracDiskInfo)]
_lib.DracGetSystemDisk.restype = ctypes.c_int
_lib.DracGetOutputs.argtypes = [ctypes.c_void_p, ctypes.POINTER(_DracDisplayInfoList)]
_lib.DracGetOutputs.restype = ctypes.c_int
_lib.DracGetPrimaryOutput.argtypes = [ctypes.c_void_p, ctypes.POINTER(_DracDisplayInfo)]
_lib.DracGetPrimaryOutput.restype = ctypes.c_int
_lib.DracGetNetworkInterfaces.argtypes = [
    ctypes.c_void_p,
    ctypes.POINTER(_DracNetworkInterfaceList),
]
_lib.DracGetNetworkInterfaces.restype = ctypes.c_int
_lib.DracGetPrimaryNetworkInterface.argtypes = [
    ctypes.c_void_p,
    ctypes.POINTER(_DracNetworkInterface),
]
_lib.DracGetPrimaryNetworkInterface.restype = ctypes.c_int
_lib.DracGetBatteryInfo.argtypes = [ctypes.c_void_p, ctypes.POINTER(_DracBattery)]
_lib.DracGetBatteryInfo.restype = ctypes.c_int

_lib.DracInitStaticPlugins.argtypes = []
_lib.DracInitStaticPlugins.restype = ctypes.c_size_t
_lib.DracInitPluginManager.argtypes = []
_lib.DracInitPluginManager.restype = None
_lib.DracShutdownPluginManager.argtypes = []
_lib.DracShutdownPluginManager.restype = None
_lib.DracAddPluginSearchPath.argtypes = [ctypes.c_char_p]
_lib.DracAddPluginSearchPath.restype = None
_lib.DracLoadPlugin.argtypes = [ctypes.c_char_p]
_lib.DracLoadPlugin.restype = ctypes.c_void_p
_lib.DracLoadPluginFromPath.argtypes = [ctypes.c_char_p]
_lib.DracLoadPluginFromPath.restype = ctypes.c_void_p
_lib.DracUnloadPlugin.argtypes = [ctypes.c_void_p]
_lib.DracUnloadPlugin.restype = None
_lib.DracPluginInitialize.argtypes = [ctypes.c_void_p, ctypes.c_void_p]
_lib.DracPluginInitialize.restype = ctypes.c_int
_lib.DracPluginIsEnabled.argtypes = [ctypes.c_void_p]
_lib.DracPluginIsEnabled.restype = ctypes.c_bool
_lib.DracPluginIsReady.argtypes = [ctypes.c_void_p]
_lib.DracPluginIsReady.restype = ctypes.c_bool
_lib.DracPluginCollectData.argtypes = [ctypes.c_void_p, ctypes.c_void_p]
_lib.DracPluginCollectData.restype = ctypes.c_int
_lib.DracPluginGetFields.argtypes = [ctypes.c_void_p]
_lib.DracPluginGetFields.restype = _DracPluginFieldList
_lib.DracPluginGetLastError.argtypes = [ctypes.c_void_p]
_lib.DracPluginGetLastError.restype = ctypes.c_void_p
_lib.DracFreePluginFieldList.argtypes = [ctypes.POINTER(_DracPluginFieldList)]
_lib.DracFreePluginFieldList.restype = None


def _decode(value: Optional[bytes]) -> str:
    if value is None:
        return ""
    return value.decode("utf-8", "surrogateescape")


def _decode_optional(value: Optional[bytes]) -> Optional[str]:
    if value is None:
        return None
    return value.decode("utf-8", "surrogateescape")


def _take_string(ptr: Optional[int]) -> str:
    if not ptr:
        return ""
    try:
        return ctypes.string_at(ptr).decode("utf-8", "surrogateescape")
    finally:
        _lib.DracFreeString(ptr)


def _check_error(code: int, context: str) -> None:
    if code != _DRAC_SUCCESS:
        raise RuntimeError(f"{context} failed with error code {int(code)}")


class ErrorCode(enum.Enum):
    ApiUnavailable = 0
    ConfigurationError = 1
    CorruptedData = 2
    InternalError = 3
    InvalidArgument = 4
    IoError = 5
    NetworkError = 6
    NotFound = 7
    NotSupported = 8
    Other = 9
    OutOfMemory = 10
    ParseError = 11
    PermissionDenied = 12
    PermissionRequired = 13
    PlatformSpecific = 14
    ResourceExhausted = 15
    Timeout = 16
    UnavailableFeature = 17
    Success = 255

    def __str__(self) -> str:
        return f"ErrorCode.{self.name}"

    __repr__ = __str__


class BatteryStatus(enum.Enum):
    Unknown = 0
    Charging = 1
    Discharging = 2
    Full = 3
    NotPresent = 4

    def __str__(self) -> str:
        return f"BatteryStatus.{self.name}"

    __repr__ = __str__


class _ReadOnly:
    __slots__ = ()

    def __init__(self, *args: Any, **kwargs: Any) -> None:
        raise TypeError(f"{type(self).__name__}: no constructor defined")

    def __setattr__(self, name: str, value: Any) -> None:
        raise AttributeError(
            f"attribute '{name}' of '{type(self).__name__}' objects is not writable"
        )

    def __delattr__(self, name: str) -> None:
        raise AttributeError(
            f"attribute '{name}' of '{type(self).__name__}' objects is not writable"
        )


def _new(cls: type, **values: Any) -> Any:
    obj = object.__new__(cls)
    for name, value in values.items():
        object.__setattr__(obj, name, value)
    return obj


class ResourceUsage(_ReadOnly):
    __slots__ = ("used_bytes", "total_bytes")

    def __repr__(self) -> str:
        return (
            f"ResourceUsage(used_bytes={self.used_bytes}, "
            f"total_bytes={self.total_bytes})"
        )


class CPUCores(_ReadOnly):
    __slots__ = ("physical", "logical")

    def __repr__(self) -> str:
        return f"CPUCores(physical={self.physical}, logical={self.logical})"


class OSInfo(_ReadOnly):
    __slots__ = ("name", "version", "id")

    def __repr__(self) -> str:
        return (
            f"OSInfo(name='{self.name}', version='{self.version}', id='{self.id}')"
        )


class DiskInfo(_ReadOnly):
    __slots__ = (
        "name",
        "mount_point",
        "filesystem",
        "drive_type",
        "total_bytes",
        "used_bytes",
        "is_system_drive",
    )

    def __repr__(self) -> str:
        return f"DiskInfo(name='{self.name}', mount_point='{self.mount_point}')"


class DisplayInfo(_ReadOnly):
    __slots__ = ("id", "width", "height", "refresh_rate", "is_primary")

    def __repr__(self) -> str:
        return (
            f"DisplayInfo(id={self.id}, {self.width}x{self.height}"
            f"@{self.refresh_rate:.6f}Hz)"
        )


class NetworkInterface(_ReadOnly):
    __slots__ = (
        "name",
        "ipv4_address",
        "ipv6_address",
        "mac_address",
        "is_up",
        "is_loopback",
    )

    def __repr__(self) -> str:
        return f"NetworkInterface(name='{self.name}')"


class Battery(_ReadOnly):
    __slots__ = ("status", "percentage", "time_remaining_secs")

    def __repr__(self) -> str:
        result = f"Battery(status={int(self.status.value)}"
        if self.percentage is not None:
            result += f", percentage={self.percentage}"
        return result + ")"


def _get_string(handle: Optional[int], func: Any, context: str) -> str:
    out = ctypes.c_void_p()
    _check_error(func(handle, ctypes.byref(out)), context)
    return _take_string(out.value)


class SystemInfo:
    __slots__ = ("_handle",)

    def __init__(self) -> None:
        handle = _lib.DracCreateCacheManager()
        if not handle:
            raise RuntimeError("Failed to create CacheManager")
        self._handle = handle

    def close(self) -> None:
        handle = getattr(self, "_handle", None)
        if handle is not None:
            self._handle = None
            _lib.DracDestroyCacheManager(handle)

    def __del__(self) -> None:
        try:
            self.close()
        except Exception:
            pass

    @staticmethod
    def get_uptime() -> int:
        """Get system uptime in seconds"""
        return int(_lib.DracGetUptime())

    def get_mem_info(self) -> ResourceUsage:
        """Get memory usage information"""
        usage = _DracResourceUsage()
        _check_error(
            _lib.DracGetMemInfo(self._handle, ctypes.byref(usage)), "get_mem_info"
        )
        return _new(
            ResourceUsage,
            used_bytes=int(usage.usedBytes),
            total_bytes=int(usage.totalBytes),
        )

    def get_cpu_cores(self) -> CPUCores:
        """Get CPU core counts"""
        cores = _DracCPUCores()
        _check_error(
            _lib.DracGetCpuCores(self._handle, ctypes.byref(cores)), "get_cpu_cores"
        )
        return _new(
            CPUCores, physical=int(cores.physical), logical=int(cores.logical)
        )

    def get_os(self) -> OSInfo:
        """Get operating system information"""
        info = _DracOSInfo()
        _check_error(
            _lib.DracGetOperatingSystem(self._handle, ctypes.byref(info)), "get_os"
        )
        try:
            return _new(
                OSInfo,
                name=_decode(info.name),
                version=_decode(info.version),
                id=_decode(info.id),
            )
        finally:
            _lib.DracFreeOSInfo(ctypes.byref(info))

    def get_desktop_environment(self) -> str:
        """Get desktop environment name"""
        return _get_string(
            self._handle, _lib.DracGetDesktopEnvironment, "get_desktop_environment"
        )

    def get_window_manager(self) -> str:
        """Get window manager name"""
        return _get_string(
            self._handle, _lib.DracGetWindowManager, "get_window_manager"
        )

    def get_shell(self) -> str:
        """Get current shell name"""
        return _get_string(self._handle, _lib.DracGetShell, "get_shell")

    def get_host(self) -> str:
        """Get hostname"""
        return _get_string(self._handle, _lib.DracGetHost, "get_host")

    def get_cpu_model(self) -> str:
        """Get CPU model name"""
        return _get_string(self._handle, _lib.DracGetCPUModel, "get_cpu_model")

    def get_gpu_model(self) -> str:
        """Get GPU model name"""
        return _get_string(self._handle, _lib.DracGetGPUModel, "get_gpu_model")

    def get_kernel_version(self) -> str:
        """Get kernel version"""
        return _get_string(
            self._handle, _lib.DracGetKernelVersion, "get_kernel_version"
        )

    def get_disk_usage(self) -> ResourceUsage:
        """Get total disk usage"""
        usage = _DracResourceUsage()
        _check_error(
            _lib.DracGetDiskUsage(self._handle, ctypes.byref(usage)), "get_disk_usage"
        )
        return _new(
            ResourceUsage,
            used_bytes=int(usage.usedBytes),
            total_bytes=int(usage.totalBytes),
        )

    def get_disks(self) -> List[DiskInfo]:
        """Get information about all disks"""
        info_list = _DracDiskInfoList()
        _check_error(
            _lib.DracGetDisks(self._handle, ctypes.byref(info_list)), "get_disks"
        )
        try:
            result = []
            for i in range(info_list.count):
                disk = info_list.items[i]
                result.append(
                    _new(
                        DiskInfo,
                        name=_decode(disk.name),
                        mount_point=_decode(disk.mountPoint),
                        filesystem=_decode(disk.filesystem),
                        drive_type=_decode(disk.driveType),
                        total_bytes=int(disk.totalBytes),
                        used_bytes=int(disk.usedBytes),
                        is_system_drive=bool(disk.isSystemDrive),
                    )
                )
            return result
        finally:
            _lib.DracFreeDiskInfoList(ctypes.byref(info_list))

    def get_system_disk(self) -> DiskInfo:
        """Get system disk information"""
        disk = _DracDiskInfo()
        _check_error(
            _lib.DracGetSystemDisk(self._handle, ctypes.byref(disk)), "get_system_disk"
        )
        try:
            return _new(
                DiskInfo,
                name=_decode(disk.name),
                mount_point=_decode(disk.mountPoint),
                filesystem=_decode(disk.filesystem),
                drive_type=_decode(disk.driveType),
                total_bytes=int(disk.totalBytes),
                used_bytes=int(disk.usedBytes),
                is_system_drive=bool(disk.isSystemDrive),
            )
        finally:
            _lib.DracFreeDiskInfo(ctypes.byref(disk))

    def get_outputs(self) -> List[DisplayInfo]:
        """Get information about all display outputs"""
        info_list = _DracDisplayInfoList()
        _check_error(
            _lib.DracGetOutputs(self._handle, ctypes.byref(info_list)), "get_outputs"
        )
        try:
            return [
                _new(
                    DisplayInfo,
                    id=int(item.id),
                    width=int(item.width),
                    height=int(item.height),
                    refresh_rate=float(item.refreshRate),
                    is_primary=bool(item.isPrimary),
                )
                for item in (info_list.items[i] for i in range(info_list.count))
            ]
        finally:
            _lib.DracFreeDisplayInfoList(ctypes.byref(info_list))

    def get_primary_output(self) -> DisplayInfo:
        """Get primary display information"""
        info = _DracDisplayInfo()
        _check_error(
            _lib.DracGetPrimaryOutput(self._handle, ctypes.byref(info)),
            "get_primary_output",
        )
        return _new(
            DisplayInfo,
            id=int(info.id),
            width=int(info.width),
            height=int(info.height),
            refresh_rate=float(info.refreshRate),
            is_primary=bool(info.isPrimary),
        )

    def get_network_interfaces(self) -> List[NetworkInterface]:
        """Get information about all network interfaces"""
        info_list = _DracNetworkInterfaceList()
        _check_error(
            _lib.DracGetNetworkInterfaces(self._handle, ctypes.byref(info_list)),
            "get_network_interfaces",
        )
        try:
            return [
                _new(
                    NetworkInterface,
                    name=_decode(iface.name),
                    ipv4_address=_decode_optional(iface.ipv4Address),
                    ipv6_address=_decode_optional(iface.ipv6Address),
                    mac_address=_decode_optional(iface.macAddress),
                    is_up=bool(iface.isUp),
                    is_loopback=bool(iface.isLoopback),
                )
                for iface in (
                    info_list.items[i] for i in range(info_list.count)
                )
            ]
        finally:
            _lib.DracFreeNetworkInterfaceList(ctypes.byref(info_list))

    def get_primary_network_interface(self) -> NetworkInterface:
        """Get primary network interface information"""
        iface = _DracNetworkInterface()
        _check_error(
            _lib.DracGetPrimaryNetworkInterface(self._handle, ctypes.byref(iface)),
            "get_primary_network_interface",
        )
        try:
            return _new(
                NetworkInterface,
                name=_decode(iface.name),
                ipv4_address=_decode_optional(iface.ipv4Address),
                ipv6_address=_decode_optional(iface.ipv6Address),
                mac_address=_decode_optional(iface.macAddress),
                is_up=bool(iface.isUp),
                is_loopback=bool(iface.isLoopback),
            )
        finally:
            _lib.DracFreeNetworkInterface(ctypes.byref(iface))

    def get_battery_info(self) -> Battery:
        """Get battery information"""
        battery = _DracBattery()
        _check_error(
            _lib.DracGetBatteryInfo(self._handle, ctypes.byref(battery)),
            "get_battery_info",
        )
        return _new(
            Battery,
            status=BatteryStatus(int(battery.status)),
            percentage=None if battery.percentage == 255 else int(battery.percentage),
            time_remaining_secs=(
                None if battery.timeRemainingSecs < 0 else int(battery.timeRemainingSecs)
            ),
        )


def _plugin_value_to_python(value: _DracPluginFieldValue) -> Any:
    kind = int(value.type)
    if kind == 0:
        return bool(value.value.boolValue)
    if kind == 1:
        return int(value.value.i64Value)
    if kind == 2:
        return int(value.value.u64Value)
    if kind == 3:
        return float(value.value.f64Value)
    if kind == 4:
        return _decode(value.value.stringValue)
    if kind == 5:
        array = value.value.arrayValue
        return [_plugin_value_to_python(array.items[i]) for i in range(array.count)]
    if kind == 6:
        fields = value.value.objectValue
        result: Dict[str, Any] = {}
        for i in range(fields.count):
            field = fields.items[i]
            result[_decode(field.key)] = _plugin_value_to_python(field.value)
        return result
    return None


def _cache_handle(cache: "SystemInfo") -> Optional[int]:
    if not isinstance(cache, SystemInfo):
        raise TypeError("cache must be a SystemInfo")
    return cache._handle


class Plugin:
    __slots__ = ("_handle",)

    def __init__(self, *args: Any, **kwargs: Any) -> None:
        raise TypeError("Plugin: no constructor defined")

    @classmethod
    def _from_handle(cls, handle: int) -> "Plugin":
        obj = object.__new__(cls)
        object.__setattr__(obj, "_handle", handle)
        return obj

    @staticmethod
    def load(name: str) -> "Plugin":
        """Load a plugin by name"""
        handle = _lib.DracLoadPlugin(name.encode("utf-8"))
        if not handle:
            raise RuntimeError(f"Failed to load plugin: {name}")
        return Plugin._from_handle(handle)

    @staticmethod
    def load_from_path(path: str) -> "Plugin":
        """Load a plugin from a specific path"""
        handle = _lib.DracLoadPluginFromPath(path.encode("utf-8"))
        if not handle:
            raise RuntimeError(f"Failed to load plugin from path: {path}")
        return Plugin._from_handle(handle)

    def close(self) -> None:
        handle = getattr(self, "_handle", None)
        if handle is not None:
            self._handle = None
            _lib.DracUnloadPlugin(handle)

    def __del__(self) -> None:
        try:
            self.close()
        except Exception:
            pass

    def initialize(self, cache: SystemInfo) -> None:
        """Initialize the plugin"""
        _check_error(
            _lib.DracPluginInitialize(self._handle, _cache_handle(cache)),
            "plugin initialize",
        )

    def is_enabled(self) -> bool:
        """Check if plugin is enabled"""
        return bool(_lib.DracPluginIsEnabled(self._handle))

    def is_ready(self) -> bool:
        """Check if plugin is ready"""
        return bool(_lib.DracPluginIsReady(self._handle))

    def collect_data(self, cache: SystemInfo) -> None:
        """Collect data from the plugin"""
        _check_error(
            _lib.DracPluginCollectData(self._handle, _cache_handle(cache)),
            "plugin collect_data",
        )

    def get_fields(self) -> Dict[str, Any]:
        """Get plugin data as typed key-value pairs"""
        fields = _lib.DracPluginGetFields(self._handle)
        try:
            result: Dict[str, Any] = {}
            for i in range(fields.count):
                field = fields.items[i]
                if field.key is not None:
                    result[_decode(field.key)] = _plugin_value_to_python(field.value)
            return result
        finally:
            _lib.DracFreePluginFieldList(ctypes.byref(fields))

    def get_last_error(self) -> str:
        """Get the last error message from the plugin"""
        return _take_string(_lib.DracPluginGetLastError(self._handle))


def init_static_plugins() -> int:
    """Initialize static plugins and return count"""
    return int(_lib.DracInitStaticPlugins())


def init_plugin_manager() -> None:
    """Initialize the plugin manager"""
    _lib.DracInitPluginManager()


def shutdown_plugin_manager() -> None:
    """Shutdown the plugin manager"""
    _lib.DracShutdownPluginManager()


def add_plugin_search_path(path: str) -> None:
    """Add a search path for plugin discovery"""
    _lib.DracAddPluginSearchPath(path.encode("utf-8"))
