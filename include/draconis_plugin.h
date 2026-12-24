/*
 * Draconis++ run-time plugin interface, ABI version 4.
 *
 * A plugin is a shared library exporting the functions below. The host opens it with
 * dlopen, checks DracPluginAbiVersion() == 4, creates one instance with CreatePlugin(),
 * and drops it with DestroyPlugin(). Draconis++ plugins built from the C++ SDK export
 * ABI version 3 from the same entry point, so neither host accepts the other's plugins:
 * the host refuses a mismatched version with
 * "Plugin ABI mismatch; rebuild the plugin with this SDK and toolchain".
 *
 * Texts go out through a caller's buffer: a function returning int64_t writes at most
 * `room` bytes to `out` (no NUL terminator) and returns the full length needed in bytes.
 * When the return value is larger than `room`, the host asks again with a bigger buffer.
 * A plugin must therefore keep its result until the next call that changes it. `out` may
 * be NULL only when `room` is 0. A negative return is an error, and so is a length above
 * 64 MiB. On the second call the host uses the returned length, which must not exceed the
 * buffer it passed.
 *
 * Functions that can fail return 0 on success, or DracErrorCode + 1 on failure, where
 * DracErrorCode is the C API error code: 1 ApiUnavailable, 2 ConfigurationError,
 * 3 CorruptedData, 4 InternalError, 5 InvalidArgument, 6 IoError, 7 NetworkError,
 * 8 NotFound, 9 NotSupported, 10 Other, 11 OutOfMemory, 12 ParseError,
 * 13 PermissionDenied, 14 PermissionRequired, 15 PlatformSpecific,
 * 16 ResourceExhausted, 17 Timeout, 18 UnavailableFeature. DracPluginCollect returns
 * 0 when there is a reading, -1 when the provider is disabled, and DracErrorCode + 1
 * on failure.
 *
 * Texts come in as (const uint8_t *text, size_t len) and are UTF-8 without a NUL
 * terminator. A NULL pointer is allowed only when `len` is 0.
 *
 * The JSON texts:
 *
 *   DracPluginMetadata:
 *     {"id":"vpn_info","name":"VPN Info","version":"0.1.0","author":"Bit",
 *      "description":"Detects VPN-like network interfaces","kind":"InfoProvider",
 *      "needs_network":true,"needs_filesystem":false,"needs_admin":false,
 *      "needs_caching":false,"fields":["active","interfaces"],
 *      "provider_id":"vpn_info","format_names":[]}
 *     `kind` is "InfoProvider" or "OutputFormat". `provider_id` is the info provider's
 *     id, or "" for an output format. `format_names` lists an output format's names, or
 *     is [] for an info provider.
 *
 *   DracPluginReading:
 *     {"id":"vpn_info","icon":"...","label":"VPN",
 *      "fields":[{"key":"active","value":{"type":"bool","value":false}}],
 *      "value":null,"error":"No active VPN interface found"}
 *     `fields`, `value` and `error` are null when absent. A field value is an object
 *     with "type" and "value": "bool" (JSON boolean), "int" (i64), "uint" (u64),
 *     "float" (f64; "nan", "inf" and "-inf" as strings for non-finite values), "text"
 *     (string), "list" (array of field values) or "object" (array of {"key","value"}
 *     entries).
 *
 *   DracPluginFormat request:
 *     {"format":"json",
 *      "data":[{"key":"os","value":"Linux"}],
 *      "readings":[<DracPluginReading JSON>, ...]}
 *
 * DracPluginStart's `context_json` is the JSON of drac.plugin.Context:
 *   {"config_dir":"...","cache_dir":"...","data_dir":"...","refreshing":false,
 *    "offers_refresh":true,"refresh_program":"/usr/bin/draconis-blood","log_level":"info"}
 *   `log_level` is the least important level the host shows: trace, debug, info, warn or error.
 */

#ifndef DRACONIS_PLUGIN_H
#define DRACONIS_PLUGIN_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* The ABI version this header describes. */
#define DRAC_PLUGIN_ABI_VERSION 4u

/* Returns DRAC_PLUGIN_ABI_VERSION. The host rejects any other value. */
uint32_t DracPluginAbiVersion(void);

/* Creates one plugin instance. Returns NULL on failure. */
void *CreatePlugin(void);

/* Destroys an instance returned by CreatePlugin. The host calls DracPluginShutdown
 * first when DracPluginStart initialized the plugin, including when it then reported
 * not ready. */
void DestroyPlugin(void *plugin);

/* The metadata JSON described above. */
int64_t DracPluginMetadata(void *plugin, uint8_t *out, size_t room);

/* Calls set_config with `toml`. Returns 0 on success, or DracErrorCode + 1 on failure;
 * DracPluginError then returns the error text. */
int32_t DracPluginSetConfig(void *plugin, const uint8_t *toml, size_t len);

/* Whether the info provider is enabled by its configuration: 1 when it is, 0 when it
 * is disabled or the plugin is not an info provider. */
int32_t DracPluginIsEnabled(void *plugin);

/* Initializes the plugin with the context from `context_json`, then checks is_ready.
 * The host calls DracPluginSetConfig first when it has settings. Returns 0 on success,
 * or DracErrorCode + 1 on failure; DracPluginError then returns the error text. The host
 * calls DracPluginShutdown when the plugin was initialized, even if it then reported
 * not ready. */
int32_t DracPluginStart(void *plugin,
                        const uint8_t *context_json,
                        size_t context_len,
                        bool ignore_cache);

/* The text of the last error from DracPluginSetConfig, DracPluginStart,
 * DracPluginCollect or DracPluginFormat. */
int64_t DracPluginError(void *plugin, uint8_t *out, size_t room);

/* Shuts the plugin down after a successful initialize. Safe to call on an instance
 * whose start failed. */
void DracPluginShutdown(void *plugin);

/* Collects one info provider reading. Returns 0 when there is a reading for
 * DracPluginReading, -1 when the provider is disabled, and DracErrorCode + 1 on
 * failure (DracPluginReading still describes the failed reading when one is
 * available). */
int32_t DracPluginCollect(void *plugin);

/* The reading JSON of the last DracPluginCollect, or "" when there is none. */
int64_t DracPluginReading(void *plugin, uint8_t *out, size_t room);

/* Formats one output format request. Returns 0 on success, or DracErrorCode + 1 on
 * failure; DracPluginError then returns the error text. */
int32_t DracPluginFormat(void *plugin, const uint8_t *request_json, size_t request_len);

/* The text of the last successful DracPluginFormat. */
int64_t DracPluginFormatted(void *plugin, uint8_t *out, size_t room);

#ifdef __cplusplus
}
#endif

#endif /* DRACONIS_PLUGIN_H */
