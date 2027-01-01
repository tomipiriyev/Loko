#include "stm32wlxx_LoRa_E5_mini_radio.h"
#include "stm32wlxx_hal.h"
#include "stm32wlxx_ll_bus.h"
#include "stm32wlxx_ll_cortex.h"
#include "stm32wlxx_ll_exti.h"
#include "stm32wlxx_ll_pwr.h"
#include "stm32wlxx_ll_rcc.h"
#include "stm32wlxx_ll_rtc.h"
#include "stm32wlxx_ll_system.h"
#include "stm32wlxx_ll_utils.h"
#include <bsp.h>

/* -------------------------------------------------------------------------- */

void bsp_lp_shutdown(bsp_wakeup_source_mask_list_t source_mask, size_t sleep_time_s) {
    LL_PWR_EnableBkUpAccess();
    __HAL_RCC_RTCAPB_CLK_ENABLE();

    HAL_PWR_DisableWakeUpPin(PWR_WAKEUP_PIN1);
    HAL_PWR_DisableWakeUpPin(PWR_WAKEUP_PIN3);
    HAL_PWREx_DisableInternalWakeUpLine();
    HAL_PWREx_DisablePullUpPullDownConfig();
    HAL_PWREx_SetRadioIRQTrigger(PWR_RADIO_IRQ_TRIGGER_NONE);
    HAL_PWREx_SetRadioBusyTrigger(PWR_RADIO_BUSY_TRIGGER_NONE);
    bsp_rtc_store_write_reg(BSP_RTC_STORE_REG_BSP_START_REASON_HINT, BSP_INTERNAL_START_REASON_HINT_NONE);

    /* Clear all related wake-up flags*/
    __HAL_PWR_CLEAR_FLAG(PWR_FLAG_SB);
    __HAL_PWR_CLEAR_FLAG(PWR_FLAG_WU);
    __HAL_PWR_CLEAR_FLAG(PWR_FLAG_WPVD);
    __HAL_PWR_CLEAR_FLAG(PWR_FLAG_WRFBUSY);

    if ((source_mask & WAKEUP_SOURCE_BUTTON_1_MASK) != 0) {
        HAL_PWR_EnableWakeUpPin(PWR_WAKEUP_PIN1);
    }

    if ((source_mask & WAKEUP_SOURCE_5V_DETECT_MASK) != 0) {
        // 5V Detect pin - PB3
        if (bsp_gpio_is_usb_charger_connect() == false) {
            HAL_PWR_EnableWakeUpPin(PWR_WAKEUP_PIN3_HIGH);
        } else {
            HAL_PWR_EnableWakeUpPin(PWR_WAKEUP_PIN3_LOW);
        }
    }

#if CONFIG_BSP_USE_RTC == 1
    if ((source_mask & WAKEUP_SOURCE_TIMER_MASK) != 0) {
        bsp_rtc_store_write_reg(BSP_RTC_STORE_REG_BSP_START_REASON_HINT, BSP_INTERNAL_START_REASON_HINT_RTC);
        HAL_PWREx_EnableInternalWakeUpLine();
        bsp_rtc_setup_wakeup_timer(sleep_time_s);
    } else {
        /* The timer of an earlier sleep keeps running through resets and would end this one at once */
        bsp_rtc_wakeup_deactivate();
    }

    /* Nobody handles the RTC underflow event, but its flag survives resets and ends every sleep at once through the
     * internal wake-up line. The radio then never receives a whole request */
    LL_RTC_DisableWriteProtection(RTC);
    LL_RTC_DisableIT_SSRU(RTC);
    LL_RTC_EnableWriteProtection(RTC);
    LL_RTC_ClearFlag_SSRU(RTC);
#endif  // CONFIG_BSP_USE_RTC == 1

    /* RAM2 Retention works only for Standby mode, shutdown disable almost all except wake-up pins and wakeup timer */
    HAL_PWREx_DisableSRAMRetention();
    if ((source_mask & WAKEUP_SOURCE_RADIO_MASK) != 0) {
        /* workaround, can't detect wakeup reason correctly, don't know why */
        bsp_rtc_store_write_reg(BSP_RTC_STORE_REG_BSP_START_REASON_HINT, BSP_INTERNAL_START_REASON_HINT_RADIO);
        HAL_PWREx_EnableInternalWakeUpLine();
        HAL_PWREx_SetRadioIRQTrigger(PWR_RADIO_IRQ_TRIGGER_WU_IT);

        /* Standby releases all pins. Keep the antenna switch on the receiver, or requests arrive about 30 dB weaker */
        HAL_PWREx_EnableGPIOPullUp(PWR_GPIO_A, RF_SW_CTRL1_PIN);
        HAL_PWREx_EnableGPIOPullDown(PWR_GPIO_A, RF_SW_CTRL2_PIN);
        HAL_PWREx_EnablePullUpPullDownConfig();

        HAL_PWR_EnterSTANDBYMode();  // Exit from here - it is MCU reboot
    } else {
        HAL_PWREx_EnterSHUTDOWNMode();  // Exit from here - it is MCU reboot
    }
}

/* -------------------------------------------------------------------------- */

void bsp_lp_sleep(void) {
    __WFI();
}

/* -------------------------------------------------------------------------- */
