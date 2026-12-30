set(source "${SDL2_SOURCE_DIR}/src/video/windows/SDL_windowsmodes.c")
file(READ "${source}" content)

set(original [=[    if (mode->driverdata == display->desktop_mode.driverdata) {
#ifdef DEBUG_MODES
        SDL_Log("WIN_SetDisplayMode: resetting to original resolution");
#endif
        status = ChangeDisplaySettingsExW(displaydata->DeviceName, NULL, NULL, CDS_FULLSCREEN, NULL);
    } else {
#ifdef DEBUG_MODES
        SDL_Log("WIN_SetDisplayMode: changing to %dx%d pixels", data->DeviceMode.dmPelsWidth, data->DeviceMode.dmPelsHeight);
#endif
        status = ChangeDisplaySettingsExW(displaydata->DeviceName, &data->DeviceMode, NULL, CDS_FULLSCREEN, NULL);
    }]=])

set(replacement [=[    DEVMODE *device_mode = &data->DeviceMode;
    DWORD flags = CDS_FULLSCREEN;

    if (mode->driverdata == display->desktop_mode.driverdata) {
        DEVMODE registry_mode;
        SDL_zero(registry_mode);
        registry_mode.dmSize = sizeof(registry_mode);

        /* A NULL mode reads the Windows profile, which can differ from the active desktop at startup. */
        if (EnumDisplaySettingsW(displaydata->DeviceName, ENUM_REGISTRY_SETTINGS, &registry_mode) &&
            registry_mode.dmPelsWidth == device_mode->dmPelsWidth &&
            registry_mode.dmPelsHeight == device_mode->dmPelsHeight &&
            registry_mode.dmBitsPerPel == device_mode->dmBitsPerPel &&
            registry_mode.dmDisplayFrequency == device_mode->dmDisplayFrequency &&
            registry_mode.dmDisplayFlags == device_mode->dmDisplayFlags) {
            device_mode = NULL;
        } else {
            /* End the fullscreen mode change without updating the saved Windows profile. */
            flags = 0;
        }
    }
#ifdef DEBUG_MODES
    if (device_mode) {
        SDL_Log("WIN_SetDisplayMode: changing to %dx%d pixels", device_mode->dmPelsWidth, device_mode->dmPelsHeight);
    } else {
        SDL_Log("WIN_SetDisplayMode: resetting to original resolution");
    }
#endif
    status = ChangeDisplaySettingsExW(displaydata->DeviceName, device_mode, NULL, flags, NULL);]=])

string(FIND "${content}" "${original}" position)
if (position GREATER_EQUAL 0)
    string(REPLACE "${original}" "${replacement}" content "${content}")
    file(WRITE "${source}" "${content}")
else ()
    string(FIND "${content}" "${replacement}" position)
    if (position EQUAL -1)
        message(FATAL_ERROR "Cannot patch SDL2 display mode restoration: unexpected source in ${source}")
    endif ()
endif ()
