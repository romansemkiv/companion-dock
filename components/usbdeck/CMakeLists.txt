idf_component_register(SRCS "usb_host_task.c" "hid_raw.c" "deck_dev.c" "usbdeck_policy.c" "usb_frame_guard.c"
                       INCLUDE_DIRS "include"
                       REQUIRES deckmodel deckproto
                       PRIV_REQUIRES breadcrumb usb hal soc log freertos heap esp_rom esp_common esp_system esp_timer)

# Every start of a USB channel by ESP-IDF's HCD goes through usb_frame_guard.c first: see the comment there.
# --undefined makes the linker take the wrapper from this library (nothing names it before --wrap does).
target_link_libraries(${COMPONENT_LIB} INTERFACE "-Wl,--wrap=usb_dwc_hal_chan_activate"
                      "-Wl,--undefined=__wrap_usb_dwc_hal_chan_activate")
