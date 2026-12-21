#include "board_io.h"
#include "ac_monitor.h"
#include "hss_board_roles.h"
#include "hss_exti.h"
#include "main.h"

/* A qualified logic-side interface interprets a low level as assertion. */
#define MUTE_PIN GPIO_PIN_14
#define STANDBY_PIN GPIO_PIN_8

static const hss_exti_input_t ac_input = HSS_BOARD_EXTI_AC_SENSE_INPUT;
static AcMonitor ac_monitor;

void board_amp_apply(AmpOutputs outputs)
{
    uint32_t low = (outputs.mute ? MUTE_PIN : 0U)
                 | (outputs.standby ? STANDBY_PIN : 0U);
    uint32_t high = (MUTE_PIN | STANDBY_PIN) & ~low;
    GPIOA->BSRR = (low << 16U) | high;
}

void board_amp_init(void)
{
    __HAL_RCC_GPIOA_CLK_ENABLE();
    board_amp_apply((AmpOutputs){.mute = true, .standby = true});
    GPIO_InitTypeDef gpio = {
        .Pin = MUTE_PIN | STANDBY_PIN,
        .Mode = GPIO_MODE_OUTPUT_PP,
        .Pull = GPIO_NOPULL,
        .Speed = GPIO_SPEED_FREQ_LOW,
    };
    HAL_GPIO_Init(GPIOA, &gpio);
}

static void record_ac_edge(uint16_t pin, void *context)
{
    (void)pin;
    (void)context;
    ac_monitor_edge(&ac_monitor, HAL_GetTick());
}

hss_result_t board_ac_init(void)
{
    __HAL_RCC_GPIOB_CLK_ENABLE();
    GPIO_InitTypeDef gpio = {
        .Pin = ac_input.pin,
        .Mode = GPIO_MODE_IT_RISING,
        .Pull = GPIO_NOPULL,
    };
    HAL_GPIO_Init(GPIOB, &gpio);
    __HAL_GPIO_EXTI_CLEAR_RISING_IT(ac_input.pin);

    hss_result_t result = hss_exti_input_register_callback(&ac_input, record_ac_edge, NULL);
    if (result != HSS_OK) {
        return result;
    }
    return hss_exti_input_enable(&ac_input);
}

bool board_ac_present(uint32_t *now_ms)
{
    uint32_t interrupts = __get_PRIMASK();
    __disable_irq();
    *now_ms = HAL_GetTick();
    bool present = ac_monitor_present(&ac_monitor, *now_ms);
    __set_PRIMASK(interrupts);
    return present;
}

void board_ac_reset(void)
{
    uint32_t interrupts = __get_PRIMASK();
    __disable_irq();
    ac_monitor_reset(&ac_monitor);
    __HAL_GPIO_EXTI_CLEAR_RISING_IT(ac_input.pin);
    __set_PRIMASK(interrupts);
}
