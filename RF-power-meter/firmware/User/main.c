/********************************** (C) COPYRIGHT *******************************
 * File Name          : main.c
 * Author             : Henry Kester
 * Version            : V1.1
 * Date               : 12/3/2026
 * Description        : ADC and display driver for RF power meter
 *********************************************************************************
 * Copyright (c) 2021 Nanjing Qinheng Microelectronics Co., Ltd.
 * Attention: This software (modified or not) and binary are used for 
 * microcontroller manufactured by Nanjing Qinheng Microelectronics.
 *******************************************************************************/

#include "debug.h"
#include "Anglas_OLED_I2C.h"
#include <stdio.h>
#include <math.h>

/* Hardware & Calibration Constants ------------------------------------------*/
// Measured 3.323V on +3V3 rail
#define ADC_VREF_V          3.323f
#define ADC_MAX_COUNTS      4095.0f

// 10M / 910k divider: (10,000,000 + 910,000) / 910,000 = 11.989011
#define DIVIDER_RATIO       ((10000000.0f + 910000.0f) / 910000.0f)

// Total DC load seen by C1: R1 (10k) + R2 (10M) + R4 (910k)
#define R_LOAD_OHMS         (10000.0f + 10000000.0f + 910000.0f)

// Ratio from Vtest (at C2) back to C1 across R1: 10.92M / 10.91M
#define C1_TO_VTEST_RATIO   (R_LOAD_OHMS / (10000000.0f + 910000.0f))

#define RF_LOAD_OHMS        50.0f

/* BAS70 (2x in series) Parameters @ ~25C ------------------------------------*/
#define DIODE_N_SERIES      2.0f
#define DIODE_IDEALITY      1.08f
#define DIODE_VT_V          0.02569f    // kT/q at 25C
#define DIODE_VTH_V         (DIODE_N_SERIES * DIODE_IDEALITY * DIODE_VT_V) // ~0.0555 V
#define DIODE_IS_A          20.0e-9f    // Typical BAS70 saturation current (~10-50 nA)

/* Low-Power Zeroing, Hysteresis & Filtering ---------------------------------*/
// Measured idle voltage at PA7 with NO RF input (nulls op-amp offset + switching noise)
#define PA7_OFFSET_V        0.0040f

// Hysteresis thresholds (above PA7_OFFSET_V) to prevent flickering at floor
#define PA7_ON_THRESH_V     0.0018f     // ~1.8 mV above offset (~ -12 dBm)
#define PA7_OFF_THRESH_V    0.0010f     // ~1.0 mV above offset (~ -15 dBm)

// Oversampling & Adaptive EMA smoothing
#define ADC_AVG_SAMPLES     256         // ~5.4 ms at 12 MHz ADCCLK
#define EMA_ALPHA_SLOW      0.18f       // Smooth when steady
#define EMA_ALPHA_FAST      0.65f       // Snappy when power changes abruptly
#define EMA_JUMP_THRESH_V   0.015f      // 15 mV jump at PA7 triggers fast tracking

/* ADC1 Init on PA7 (ADC_Channel_7) ------------------------------------------*/
static void ADC1_PA7_Init(void) {
    if (SystemCoreClock > 112000000) {
        RCC_PCLK2Config(RCC_HCLK_Div2);
    }
    RCC_ADCCLKConfig(RCC_PCLK2_Div6);

    RCC_APB2PeriphClockCmd(RCC_APB2Periph_GPIOA | RCC_APB2Periph_ADC1, ENABLE);

    GPIO_InitTypeDef GPIO_InitStructure = {0};
    GPIO_InitStructure.GPIO_Pin  = GPIO_Pin_7;
    GPIO_InitStructure.GPIO_Mode = GPIO_Mode_AIN;
    GPIO_Init(GPIOA, &GPIO_InitStructure);

    ADC_DeInit(ADC1);

    ADC_InitTypeDef ADC_InitStructure = {0};
    ADC_InitStructure.ADC_Mode               = ADC_Mode_Independent;
    ADC_InitStructure.ADC_ScanConvMode       = DISABLE;
    ADC_InitStructure.ADC_ContinuousConvMode = DISABLE;
    ADC_InitStructure.ADC_ExternalTrigConv   = ADC_ExternalTrigConv_None;
    ADC_InitStructure.ADC_DataAlign          = ADC_DataAlign_Right;
    ADC_InitStructure.ADC_NbrOfChannel       = 1;
    ADC_Init(ADC1, &ADC_InitStructure);

    ADC_Cmd(ADC1, ENABLE);

    ADC_ResetCalibration(ADC1);
    while (ADC_GetResetCalibrationStatus(ADC1));
    ADC_StartCalibration(ADC1);
    while (ADC_GetCalibrationStatus(ADC1));
}

// Returns floating-point average voltage directly (preserves sub-LSB precision)
static float ADC1_Read_PA7_Volts(uint16_t samples) {
    uint32_t sum = 0;
    ADC_RegularChannelConfig(ADC1, ADC_Channel_7, 1, ADC_SampleTime_239Cycles5);

    for (uint16_t i = 0; i < samples; i++) {
        ADC_SoftwareStartConvCmd(ADC1, ENABLE);
        while (!ADC_GetFlagStatus(ADC1, ADC_FLAG_EOC));
        sum += ADC_GetConversionValue(ADC1);
    }
    return ((float)sum / ((float)samples * ADC_MAX_COUNTS)) * ADC_VREF_V;
}

/* Bessel I0 Rectifier Solver ------------------------------------------------*/
// Computes ln(I0(x)) and ratio I1(x)/I0(x) without float overflow
static void bessel_ln_i0_and_ratio(float x, float *ln_i0, float *ratio) {
    if (x <= 12.0f) {
        float half_x = 0.5f * x;
        float x2 = half_x * half_x;
        float t0 = 1.0f, s0 = 1.0f;
        float t1 = half_x, s1 = half_x;

        for (uint8_t k = 1; k <= 25; k++) {
            float kf = (float)k;
            t0 *= x2 / (kf * kf);
            s0 += t0;
            t1 *= x2 / (kf * (kf + 1.0f));
            s1 += t1;
            if (t0 < 1.0e-8f * s0) break;
        }
        *ln_i0 = logf(s0);
        *ratio = s1 / s0;
    } else {
        float z = 1.0f / x;
        float z2 = z * z;
        float z3 = z2 * z;
        float p0 = 1.0f + 0.125f * z + 0.0703125f * z2 + 0.0732421875f * z3;
        float p1 = 1.0f - 0.375f * z - 0.1171875f * z2 - 0.1025390625f * z3;

        *ln_i0 = x - 0.5f * logf(6.2831853f * x) + logf(p0);
        *ratio = p1 / p0;
    }
}

// Reconstructs RF peak voltage from DC voltage at C1 across both square-law & linear regions
static float reconstruct_vpeak_from_vdc(float v_dc) {
    if (v_dc <= 0.0f) return 0.0f;

    // Target: ln(I0(x)) = Y, where x = Vpeak / Vth
    float y = (v_dc / DIODE_VTH_V) + logf(1.0f + (v_dc / (DIODE_IS_A * R_LOAD_OHMS)));
    if (y <= 1.0e-7f) return 0.0f;

    // Initial guess
    float x;
    if (y < 2.0f) {
        x = 2.0f * sqrtf(y);
    } else {
        x = y + 0.5f * logf(6.2831853f * (y + 1.5f));
    }

    // Newton-Raphson (converges in 3-5 iterations across full 0..40V range)
    for (uint8_t iter = 0; iter < 6; iter++) {
        float f, df;
        bessel_ln_i0_and_ratio(x, &f, &df);
        float err = f - y;
        x -= err / df;
        if (x < 1.0e-6f) x = 1.0e-6f;
        if (fabsf(err) < 1.0e-5f) break;
    }

    return x * DIODE_VTH_V;
}

int main(void) {
    NVIC_PriorityGroupConfig(NVIC_PriorityGroup_1);
    SystemCoreClockUpdate();
    Delay_Init();

    ADC1_PA7_Init();
    OLED_Init();

    char line[24];
    float v_pa7_filt = ADC1_Read_PA7_Volts(ADC_AVG_SAMPLES);
    uint8_t rf_active = 0;

    while (1) {
        float v_pa7_raw = ADC1_Read_PA7_Volts(ADC_AVG_SAMPLES);

        // Adaptive EMA smoothing for display stability + fast step response
        float diff = fabsf(v_pa7_raw - v_pa7_filt);
        float alpha = (diff > EMA_JUMP_THRESH_V || diff > 0.12f * v_pa7_filt)
                      ? EMA_ALPHA_FAST
                      : EMA_ALPHA_SLOW;
        v_pa7_filt += alpha * (v_pa7_raw - v_pa7_filt);

        // Offset-compensated signal at PA7
        float v_sig = v_pa7_filt - PA7_OFFSET_V;
        if (v_sig < 0.0f) v_sig = 0.0f;

        // Hysteresis gate around noise/offset floor
        if (!rf_active && v_sig >= PA7_ON_THRESH_V) {
            rf_active = 1;
        } else if (rf_active && v_sig <= PA7_OFF_THRESH_V) {
            rf_active = 0;
        }

        float v_peak = 0.0f;
        float p_watts = 0.0f;

        if (rf_active) {
            float v_c1 = v_sig * DIVIDER_RATIO * C1_TO_VTEST_RATIO;
            v_peak = reconstruct_vpeak_from_vdc(v_c1);
            p_watts = (v_peak * v_peak) / (2.0f * RF_LOAD_OHMS);
        }

        // Row 0: Smoothed PA7 voltage in V (3 decimal places)
        int32_t pa7_mv = (int32_t)(v_pa7_filt * 1000.0f + 0.5f);
        snprintf(line, sizeof(line), "PA7: %ld.%03ld V",
                 (long)(pa7_mv / 1000), (long)(pa7_mv % 1000));
        OLED_WriteRow(0, line);

        // Row 1: Reconstructed RF Peak Voltage in V (2 decimal places)
        int32_t vpk_cv = (int32_t)(v_peak * 100.0f + 0.5f);
        snprintf(line, sizeof(line), "Vpk: %ld.%02ld V",
                 (long)(vpk_cv / 100), (long)(vpk_cv % 100));
        OLED_WriteRow(1, line);

        // Row 2: RF Power (auto-scale mW vs W)
        if (p_watts < 1.0f) {
            int32_t p_mw_x10 = (int32_t)(p_watts * 10000.0f + 0.5f);
            snprintf(line, sizeof(line), "Pwr: %ld.%ld mW",
                     (long)(p_mw_x10 / 10), (long)(p_mw_x10 % 10));
        } else {
            int32_t p_w_x100 = (int32_t)(p_watts * 100.0f + 0.5f);
            snprintf(line, sizeof(line), "Pwr: %ld.%02ld W",
                     (long)(p_w_x100 / 100), (long)(p_w_x100 % 100));
        }
        OLED_WriteRow(2, line);

        // Row 3: Power in dBm
        if (p_watts > 0.0f) {
            float dbm = 10.0f * log10f(p_watts * 1000.0f);
            int32_t dbm_x10 = (int32_t)(dbm >= 0 ? (dbm * 10.0f + 0.5f) : (dbm * 10.0f - 0.5f));
            int32_t abs_dbm = dbm_x10 < 0 ? -dbm_x10 : dbm_x10;
            snprintf(line, sizeof(line), "Lvl: %s%ld.%ld dBm",
                     (dbm_x10 < 0) ? "-" : "",
                     (long)(abs_dbm / 10), (long)(abs_dbm % 10));
        } else {
            snprintf(line, sizeof(line), "Lvl: ---.- dBm");
        }
        OLED_WriteRow(3, line);

        Delay_Ms(100);
    }
}