#include "audio_adc.h"
#include "main.h"
#include "settings.h"

typedef struct {
    uint32_t timestamp;
    uint32_t generation;
    uint16_t span;
    bool saturated;
} AudioWindow;

static ADC_HandleTypeDef audio_adc;
static DMA_HandleTypeDef audio_dma;
static TIM_HandleTypeDef sample_timer;
static volatile uint16_t samples[2U * AUDIO_WINDOW_SAMPLES] __attribute__((aligned(4)));
static volatile AudioWindow latest_window;
static volatile bool adc_failed;
static AudioDetector detector;
static uint32_t consumed_generation;

static bool init_timer(void)
{
    /* The reference board uses an undivided APB clock, so TIM3 runs at PCLK1. */
    uint32_t clock_hz = HAL_RCC_GetPCLK1Freq();
    if (clock_hz % AUDIO_SAMPLE_HZ != 0U || clock_hz / AUDIO_SAMPLE_HZ > 65536U
        || clock_hz < AUDIO_SAMPLE_HZ) {
        return false;
    }

    __HAL_RCC_TIM3_CLK_ENABLE();
    sample_timer.Instance = TIM3;
    sample_timer.Init.Period = clock_hz / AUDIO_SAMPLE_HZ - 1U;
    sample_timer.Init.CounterMode = TIM_COUNTERMODE_UP;
    sample_timer.Init.ClockDivision = TIM_CLOCKDIVISION_DIV1;
    TIM_MasterConfigTypeDef trigger = {.MasterOutputTrigger = TIM_TRGO_UPDATE};
    return HAL_TIM_Base_Init(&sample_timer) == HAL_OK
        && HAL_TIMEx_MasterConfigSynchronization(&sample_timer, &trigger) == HAL_OK;
}

static bool init_dma(void)
{
    __HAL_RCC_DMA1_CLK_ENABLE();
    audio_dma.Instance = DMA1_Channel1;
    audio_dma.Init = (DMA_InitTypeDef){
        .Request = DMA_REQUEST_ADC1,
        .Direction = DMA_PERIPH_TO_MEMORY,
        .PeriphInc = DMA_PINC_DISABLE,
        .MemInc = DMA_MINC_ENABLE,
        .PeriphDataAlignment = DMA_PDATAALIGN_HALFWORD,
        .MemDataAlignment = DMA_MDATAALIGN_HALFWORD,
        .Mode = DMA_CIRCULAR,
        .Priority = DMA_PRIORITY_LOW,
    };
    if (HAL_DMA_Init(&audio_dma) != HAL_OK) {
        return false;
    }
    __HAL_LINKDMA(&audio_adc, DMA_Handle, audio_dma);
    HAL_NVIC_SetPriority(DMA1_Channel1_IRQn, 2, 0);
    HAL_NVIC_EnableIRQ(DMA1_Channel1_IRQn);
    return true;
}

bool audio_adc_start(void)
{
    __HAL_RCC_GPIOA_CLK_ENABLE();
    __HAL_RCC_ADC_CLK_ENABLE();
    GPIO_InitTypeDef gpio = {
        .Pin = GPIO_PIN_12,
        .Mode = GPIO_MODE_ANALOG,
        .Pull = GPIO_NOPULL,
    };
    HAL_GPIO_Init(GPIOA, &gpio);

    audio_adc.Instance = ADC1;
    audio_adc.Init = (ADC_InitTypeDef){
        .ClockPrescaler = ADC_CLOCK_SYNC_PCLK_DIV2,
        .Resolution = ADC_RESOLUTION_12B,
        .DataAlign = ADC_DATAALIGN_RIGHT,
        .ScanConvMode = ADC_SCAN_DISABLE,
        .EOCSelection = ADC_EOC_SINGLE_CONV,
        .NbrOfConversion = 1,
        .ExternalTrigConv = ADC_EXTERNALTRIG_T3_TRGO,
        .ExternalTrigConvEdge = ADC_EXTERNALTRIGCONVEDGE_RISING,
        .DMAContinuousRequests = ENABLE,
        .Overrun = ADC_OVR_DATA_PRESERVED,
        .SamplingTimeCommon1 = ADC_SAMPLETIME_79CYCLES_5,
        .SamplingTimeCommon2 = ADC_SAMPLETIME_79CYCLES_5,
        .TriggerFrequencyMode = ADC_TRIGGER_FREQ_LOW,
    };
    ADC_ChannelConfTypeDef channel = {
        .Channel = ADC_CHANNEL_12,
        .Rank = ADC_REGULAR_RANK_1,
        .SamplingTime = ADC_SAMPLINGTIME_COMMON_1,
    };

    if (!init_timer() || !init_dma() || HAL_ADC_Init(&audio_adc) != HAL_OK
        || HAL_ADC_ConfigChannel(&audio_adc, &channel) != HAL_OK
        || HAL_ADCEx_Calibration_Start(&audio_adc) != HAL_OK) {
        return false;
    }
    HAL_NVIC_SetPriority(ADC1_IRQn, 2, 0);
    HAL_NVIC_EnableIRQ(ADC1_IRQn);
    return HAL_ADC_Start_DMA(&audio_adc, (uint32_t *)samples, 2U * AUDIO_WINDOW_SAMPLES) == HAL_OK
        && HAL_TIM_Base_Start(&sample_timer) == HAL_OK;
}

static void publish_window(const volatile uint16_t *window)
{
    uint16_t minimum = 4095U;
    uint16_t maximum = 0;
    unsigned clipped = 0;
    for (unsigned i = 0; i < AUDIO_WINDOW_SAMPLES; ++i) {
        uint16_t sample = window[i];
        if (sample < minimum) {
            minimum = sample;
        }
        if (sample > maximum) {
            maximum = sample;
        }
        if (sample <= AUDIO_RAIL_MARGIN_COUNTS || sample >= 4095U - AUDIO_RAIL_MARGIN_COUNTS) {
            ++clipped;
        }
    }

    latest_window.timestamp = HAL_GetTick();
    latest_window.span = maximum - minimum;
    latest_window.saturated = clipped >= (9U * AUDIO_WINDOW_SAMPLES) / 10U;
    ++latest_window.generation;
}

void DMA1_Channel1_IRQHandler(void)
{
    HAL_DMA_IRQHandler(&audio_dma);
}

void ADC1_IRQHandler(void)
{
    HAL_ADC_IRQHandler(&audio_adc);
}

void HAL_ADC_ConvHalfCpltCallback(ADC_HandleTypeDef *adc)
{
    if (adc == &audio_adc) {
        publish_window(samples);
    }
}

void HAL_ADC_ConvCpltCallback(ADC_HandleTypeDef *adc)
{
    if (adc == &audio_adc) {
        publish_window(&samples[AUDIO_WINDOW_SAMPLES]);
    }
}

void HAL_ADC_ErrorCallback(ADC_HandleTypeDef *adc)
{
    if (adc == &audio_adc) {
        adc_failed = true;
    }
}

AudioStatus audio_adc_status(void)
{
    uint32_t interrupts = __get_PRIMASK();
    __disable_irq();
    AudioWindow window = latest_window;
    bool failed = adc_failed;
    uint32_t now = HAL_GetTick();
    __set_PRIMASK(interrupts);

    if (failed) {
        return (AudioStatus){0};
    }
    if (window.generation != consumed_generation) {
        if (window.generation - consumed_generation != 1U) {
            detector = (AudioDetector){0};
        }
        consumed_generation = window.generation;
        audio_detector_window(&detector, window.timestamp, window.span, window.saturated);
    }
    return audio_detector_status(&detector, now);
}
