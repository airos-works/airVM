/* SPDX-License-Identifier: GPL-2.0-or-later
 *
 * In-process TPM 2.0 for airVM's private QEMU build. QEMU permits one TPM
 * backend per instance. libtpms keeps a per-machine NVChip file.
 */
#include "qemu/osdep.h"
#include "qemu/error-report.h"
#include "qemu/module.h"
#include "system/tpm_backend.h"
#include "system/tpm_util.h"
#include "tpm_int.h"
#include <libtpms/tpm_library.h>
#include <libtpms/tpm_memory.h>
#include <libtpms/tpm_tis.h>

/* The pinned libtpms TPM 2 simulator uses this path for file-backed NV.
 * TPM_PATH alone applies only to the library's separate nvfile layer. */
extern const char *s_NvFilePath;
static char *nv_file;
static bool initialized;
static uint8_t locality;

static TPM_RESULT get_locality(TPM_MODIFIER_INDICATOR *value, uint32_t number)
{
    *value = locality;
    return 0;
}

static void finish_tpm(Object *obj)
{
    if (initialized) {
        TPMLIB_Terminate();
        initialized = false;
    }
}

static void destroy_backend(Object *obj)
{
    finish_tpm(obj);
    s_NvFilePath = NULL;
    g_clear_pointer(&nv_file, g_free);
}

static int start_tpm(TPMBackend *backend, size_t size)
{
    struct libtpms_callbacks callbacks = {
        .sizeOfStruct = sizeof(callbacks),
        .tpm_io_getlocality = get_locality,
    };

    finish_tpm(OBJECT(backend));
    if (TPMLIB_ChooseTPMVersion(TPMLIB_TPM_VERSION_2) ||
        TPMLIB_RegisterCallbacks(&callbacks) ||
        TPMLIB_SetBufferSize(size ? size : 4096, NULL, NULL) > 4096 ||
        TPMLIB_MainInit()) {
        error_report("Could not initialize the virtual TPM");
        return -1;
    }
    initialized = true;
    return 0;
}

static void request(TPMBackend *backend, TPMBackendCmd *cmd, Error **errp)
{
    unsigned char *response = NULL;
    uint32_t capacity = 0, len = 0;

    locality = cmd->locty;
    if (!initialized ||
        TPMLIB_Process(&response, &len, &capacity, (unsigned char *)cmd->in,
                       cmd->in_len) || len < 10 || len > cmd->out_len) {
        tpm_util_write_fatal_error_response(cmd->out, cmd->out_len);
        error_setg(errp, "Virtual TPM command failed");
    } else {
        memcpy(cmd->out, response, len);
        cmd->selftest_done = tpm_util_is_selftest(cmd->in, cmd->in_len)
                             && !tpm_cmd_get_errcode(response);
    }
    TPM_Free(response);
}

static void cancel_command(TPMBackend *backend)
{
    TPMLIB_CancelCommand();
}

static TPMVersion version(TPMBackend *backend)
{
    return TPM_VERSION_2_0;
}

static size_t buffer_size(TPMBackend *backend)
{
    return 4096;
}

static bool established(TPMBackend *backend)
{
    TPM_BOOL result = false;
    return initialized && !TPM_IO_TpmEstablished_Get(&result) && result;
}

static int reset_established(TPMBackend *backend, uint8_t loc)
{
    locality = loc;
    return TPM_IO_TpmEstablished_Reset() ? -1 : 0;
}

static TpmTypeOptions *options(TPMBackend *backend)
{
    TpmTypeOptions *result = g_new0(TpmTypeOptions, 1);
    result->type = TPM_TYPE_EMULATOR;
    result->u.emulator.data = g_new0(TPMEmulatorOptions, 1);
    result->u.emulator.data->chardev = g_strdup("libtpms");
    return result;
}

static TPMBackend *create_backend(QemuOpts *opts)
{
    const char *path = qemu_opt_get(opts, "path");
    if (!path || !g_path_is_absolute(path) || !g_file_test(path, G_FILE_TEST_IS_DIR)
        || setenv("TPM_PATH", path, 1)) {
        error_report("Expected a machine directory for TPM state");
        return NULL;
    }
    nv_file = g_build_filename(path, "NVChip", NULL);
    if (g_file_test(nv_file, G_FILE_TEST_IS_SYMLINK)) {
        error_report("Invalid TPM state file");
        g_clear_pointer(&nv_file, g_free);
        return NULL;
    }
    s_NvFilePath = nv_file;
    return TPM_BACKEND(object_new("tpm-emulator"));
}

static const QemuOptDesc arguments[] = {
    TPM_STANDARD_CMDLINE_OPTS,
    { .name = "path", .type = QEMU_OPT_STRING, .help = "TPM state directory" },
    {}
};

static void init_class(ObjectClass *klass, const void *data)
{
    TPMBackendClass *k = TPM_BACKEND_CLASS(klass);
    k->type = TPM_TYPE_EMULATOR;
    k->desc = "airVM TPM 2.0 (libtpms)";
    k->opts = arguments;
    k->create = create_backend;
    k->startup_tpm = start_tpm;
    k->cancel_cmd = cancel_command;
    k->get_tpm_version = version;
    k->get_buffer_size = buffer_size;
    k->get_tpm_established_flag = established;
    k->reset_tpm_established_flag = reset_established;
    k->get_tpm_options = options;
    k->handle_request = request;
}

static void register_backend(void)
{
    static const TypeInfo info = {
        .name = "tpm-emulator",
        .parent = TYPE_TPM_BACKEND,
        .class_init = init_class,
        .instance_finalize = destroy_backend,
    };
    type_register_static(&info);
}
type_init(register_backend)
