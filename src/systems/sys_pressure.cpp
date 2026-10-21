#include <systems/sys_pressure.h>

#include <assert.h>

#include <operation/fw_config.h>

bool sysPressureInit(void)
{
    assert(FW_PIN_PRESSURE_ANALOG >= 0);
    assert(FW_ADC_MAX_COUNTS > 0L);
    pinMode(FW_PIN_PRESSURE_ANALOG, INPUT);
    analogReadResolution(12);
    analogSetPinAttenuation(FW_PIN_PRESSURE_ANALOG, ADC_11db);
    return true;
}

bool sysPressureReadHpa(const FwConfig *config, int32_t *pressureHpa, int32_t *adcMillivolts)
{
    int raw = 0;
    int32_t adcMv = 0L;
    int32_t sensorMv = 0L;
    assert(config != nullptr);
    assert(pressureHpa != nullptr);
    if ((config == nullptr) || (pressureHpa == nullptr)
        || (config->dividerMultiplierX1000 < FW_MIN_DIVIDER_X1000)
        || (config->dividerMultiplierX1000 > FW_MAX_DIVIDER_X1000)) {
        return false;
    }
    raw = analogRead(FW_PIN_PRESSURE_ANALOG);
    if ((raw <= 0) || (raw >= FW_ADC_MAX_COUNTS)) {
        return false;
    }
    adcMv = (int32_t)analogReadMilliVolts(FW_PIN_PRESSURE_ANALOG);
    sensorMv = (adcMv * config->dividerMultiplierX1000) / 1000L;
    if ((adcMv <= 0L) || (sensorMv < FW_SENSOR_MIN_MV - 100L)
        || (sensorMv > FW_SENSOR_MAX_MV + 100L)) {
        return false;
    }
    *pressureHpa = (sensorMv - FW_SENSOR_ZERO_MV) / FW_SENSOR_MV_PER_HPA;
    if (adcMillivolts != nullptr) {
        *adcMillivolts = adcMv;
    }
    return true;
}

static bool sysPressureCalibrationSample(int32_t *adcMv)
{
    int32_t minimum = FW_ADC_REFERENCE_MV;
    int32_t maximum = 0L;
    int32_t sum = 0L;
    assert(adcMv != nullptr);
    assert(FW_SENSOR_ZERO_MV > 0L);
    if (adcMv == nullptr) { return false; }
    for (uint32_t sample = 0U; sample < 16U; ++sample) {
        const int raw = analogRead(FW_PIN_PRESSURE_ANALOG);
        const int32_t mv = (int32_t)analogReadMilliVolts(FW_PIN_PRESSURE_ANALOG);
        if ((raw <= 0) || (raw >= FW_ADC_MAX_COUNTS)
            || (mv < (FW_SENSOR_ZERO_MV * 1000L) / FW_MAX_DIVIDER_X1000)
            || (mv > (FW_SENSOR_ZERO_MV * 1000L) / FW_MIN_DIVIDER_X1000)) {
            return false;
        }
        minimum = mv < minimum ? mv : minimum;
        maximum = mv > maximum ? mv : maximum;
        sum += mv;
        delay(20U);
    }
    if (maximum - minimum > 20L) { return false; }
    *adcMv = sum / 16L;
    return true;
}

bool sysPressureCalibrate(FwConfig *config)
{
    int32_t adcMv = 0L;
    assert(config != nullptr);
    assert(FW_SENSOR_ZERO_MV > 0L);
    if ((config == nullptr) || !sysPressureCalibrationSample(&adcMv)) {
        return false;
    }
    const int32_t divider = (FW_SENSOR_ZERO_MV * 1000L) / adcMv;
    if ((divider < FW_MIN_DIVIDER_X1000) || (divider > FW_MAX_DIVIDER_X1000)) {
        return false;
    }
    Serial.printf("PRESSURE: calibration divider_x1000=%ld adc_mV=%ld\n", divider, adcMv);
    return fwPressureCalibrationSave(config, divider);
}
