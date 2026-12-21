#include "TwinpadNfc.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#endif

namespace twinpad {

namespace {

std::string tempDirectory() {
#ifdef _WIN32
    const char* tmp = std::getenv("TEMP");
    if (tmp == nullptr || *tmp == '\0')
        tmp = std::getenv("TMP");
    if (tmp == nullptr || *tmp == '\0')
        tmp = ".";
    return tmp;
#else
    const char* xdg = std::getenv("XDG_RUNTIME_DIR");
    if (xdg != nullptr && *xdg != '\0')
        return xdg;
    const char* tmp = std::getenv("TMPDIR");
    if (tmp != nullptr && *tmp != '\0')
        return tmp;
    return "/tmp";
#endif
}

}  // namespace

std::string nfcBridgePath() {
    const char* override_path = std::getenv("TWINPAD_NFC_FILE");
    if (override_path != nullptr && *override_path != '\0')
        return override_path;
#ifdef _WIN32
    return tempDirectory() + "\\twinpad-nfc.bin";
#else
    return tempDirectory() + "/twinpad-nfc.bin";
#endif
}

bool writeNfcBridgeFile(const std::string& path, const twinpad_nfc_tag& tag) {
    if (!tag.present)
        return removeNfcBridgeFile(path);
    if (path.empty())
        return false;

    const std::string temp_path = path + ".tmp";
    std::FILE* file = std::fopen(temp_path.c_str(), "wb");
    if (file == nullptr)
        return false;

    // El wire entrega 540 B; el SDK conserva los primeros 532 B porque Cemu
    // solo usa la parte de datos. Azahar lee 540 B y no valida la contraseña.
    unsigned char dump[540] = {};
    static_assert(sizeof(twinpad_nfc_tag::data) == 532, "tamano NFC inesperado");
    std::memcpy(dump, tag.data, sizeof(tag.data));
    const bool written = std::fwrite(dump, 1, sizeof(dump), file) == sizeof(dump);
    const bool closed = std::fclose(file) == 0;
    if (!written || !closed) {
        std::remove(temp_path.c_str());
        return false;
    }
#ifdef _WIN32
    // std::rename no reemplaza un archivo existente en Windows; Azahar puede
    // tener abierto el puente mientras se actualiza el Amiibo.
    if (!MoveFileExA(temp_path.c_str(), path.c_str(),
            MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
        std::remove(temp_path.c_str());
        return false;
    }
#else
    if (std::rename(temp_path.c_str(), path.c_str()) != 0) {
        std::remove(temp_path.c_str());
        return false;
    }
#endif
    return true;
}

bool removeNfcBridgeFile(const std::string& path) {
    if (path.empty())
        return true;
    return std::remove(path.c_str()) == 0;
}

}  // namespace twinpad
