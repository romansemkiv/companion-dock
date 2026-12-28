/* A periodic channel must not be started at a microframe boundary (ESP32-P4, high speed).
 *
 * The DWC2 host core (descriptor DMA) reads the next frame's entry of the periodic frame list at the change of
 * microframe 6 to 7. A periodic channel enabled (HCCHAR.ChEna) within about 100 ns of that read hangs: HCCHAR says
 * enabled and its qTD stays active, but nothing goes on the bus, no channel interrupt ever comes and a halt request
 * (ChDis) is never answered. Only a port reset frees it; on a deck that is the ~7 s "stopped taking data" reset.
 * Measured on this board with a Stream Deck XL's interrupt OUT: every hang, the ones in use and the ones provoked
 * by starting writes on purpose at chosen moments, started with HFNUM.FrRem at 4 or less in microframe 6 and read
 * FrRem 1 in microframe 7 right after; none at the other seven boundaries. There, 2-5 % of starts hung. Leaving the
 * channel's bit in the frame list cleared until it was started made no difference, and a channel can't stay
 * enabled between transfers instead (the core raises BNA at the spent descriptor and never halts).
 * espressif/esp-usb#627 looks like the same hang on the ESP32-S3.
 *
 * So the HCD's every start of a channel goes through here (-Wl,--wrap=usb_dwc_hal_chan_activate, CMakeLists.txt):
 * an interrupt or isochronous channel of the high-speed controller with its port at high speed is not started in
 * the last 10 us or the first 5 us of any microframe (FrRem counts 3750 down to 0 at HS); it waits for that to
 * pass, at most ~15 us and never more than 30 us. With it, starts provoked at the bad moment hung 0 times in 3 000
 * (7 in 2 600 without it), and a dock that had hung every 6-9 hours ran for days without a hang. The HCD calls
 * this in its critical section, as it does the original: nothing comes between the check and the enable but the
 * three register writes before it. Control and bulk channels, the full-speed controller and a full-speed port pass
 * unchanged. */
#include <stdint.h>
#include "esp_timer.h"
#include "hal/usb_dwc_hal.h"
#include "soc/usb_dwc_struct.h"

#define GUARD_END_TICKS 300           /* the last 10 us of a microframe (30 FrRem ticks a us) */
#define GUARD_START_TICKS (3750 - 150) /* and its first 5 us */
#define GUARD_MAX_US 30

void __real_usb_dwc_hal_chan_activate(usb_dwc_hal_chan_t *chan_obj, void *xfer_desc_list, int desc_list_len,
                                      int start_idx);

static inline bool near_boundary(uint32_t rem)
{
    return rem < GUARD_END_TICKS || rem > GUARD_START_TICKS;
}

void __wrap_usb_dwc_hal_chan_activate(usb_dwc_hal_chan_t *chan_obj, void *xfer_desc_list, int desc_list_len,
                                      int start_idx)
{
    usb_dwc_dev_t *hs = &USB_DWC_HS;
    const bool periodic = chan_obj->type == USB_DWC_XFER_TYPE_INTR || chan_obj->type == USB_DWC_XFER_TYPE_ISOCHRONOUS;
    const bool on_hs = (uintptr_t)chan_obj->regs - (uintptr_t)hs < sizeof(*hs);
    if (periodic && on_hs && usb_dwc_ll_hprt_get_speed(hs) == USB_DWC_SPEED_HIGH &&
        near_boundary(usb_dwc_ll_hfnum_get_frame_time_rem(hs))) {
        const int64_t t0 = esp_timer_get_time();
        while (near_boundary(usb_dwc_ll_hfnum_get_frame_time_rem(hs)) && esp_timer_get_time() - t0 <= GUARD_MAX_US) {
        }
    }
    __real_usb_dwc_hal_chan_activate(chan_obj, xfer_desc_list, desc_list_len, start_idx);
}
