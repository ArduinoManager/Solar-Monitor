/*

  This sketch (“The Software”) and the related documentation (“The Documentation”) are supplied to you
  by the Author in consideration of your agreement to the following terms, and your use or installation of The Software and the use of The Documentation
  constitutes acceptance of these terms.
  If you do not agree with these terms, please do not use or install The Software.
  The Author grants you a personal, non-exclusive license, under author's copyrights in this original software, to use The Software.
  Except as expressly stated in this notice, no other rights or licenses, express or implied, are granted by the Author, including but not limited to any
  patent rights that may be infringed by your derivative works or by other works in which The Software may be incorporated.
  The Software and the Documentation are provided by the Author on an "AS IS" basis.  THE AUTHOR MAKES NO WARRANTIES, EXPRESS OR IMPLIED, INCLUDING WITHOUT
  LIMITATION THE IMPLIED WARRANTIES OF NON-INFRINGEMENT, MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE, REGARDING THE SOFTWARE OR ITS USE AND OPERATION
  ALONE OR IN COMBINATION WITH YOUR PRODUCTS. IN NO EVENT SHALL THE AUTHOR BE LIABLE FOR ANY SPECIAL, INDIRECT, INCIDENTAL OR CONSEQUENTIAL DAMAGES (INCLUDING,
  BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION) ARISING IN ANY WAY OUT OF THE USE,
  REPRODUCTION AND MODIFICATION OF THE SOFTWARE AND OR OF THE DOCUMENTATION, HOWEVER CAUSED AND WHETHER UNDER THEORY OF CONTRACT, TORT (INCLUDING NEGLIGENCE),
  STRICT LIABILITY OR OTHERWISE, EVEN IF THE AUTHOR HAS BEEN ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
*/

#include "ina226.h"

#include <math.h>
#include <stddef.h>

#include "pico/stdlib.h"

#define INA226_MODE_POWER_DOWN 0x0000
#define INA226_MODE_TRIGGERED 0x0003

#define INA226_AVERAGING_SHIFT 9
#define INA226_BUS_TIME_SHIFT 6
#define INA226_SHUNT_TIME_SHIFT 3

#define INA226_BUS_VOLTAGE_LSB 0.00125f
#define INA226_SHUNT_VOLTAGE_LSB 0.0000025f

static const ina226_config_t default_config = {
    .shunt_resistance_ohms = INA226_DEFAULT_SHUNT_RESISTANCE_OHMS,
    .voltage_gain = INA226_DEFAULT_VOLTAGE_GAIN,
    .voltage_offset = INA226_DEFAULT_VOLTAGE_OFFSET,
    .averaging = INA226_DEFAULT_AVERAGING,
    .bus_conversion_time = INA226_CONVERSION_TIME_1100US,
    .shunt_conversion_time = INA226_CONVERSION_TIME_1100US};

static ina226_status_t ina226_write_register(ina226_t *device, uint8_t reg, uint16_t value)
{
    uint8_t buffer[3];

    buffer[0] = reg;
    buffer[1] = (uint8_t)(value >> 8);
    buffer[2] = (uint8_t)value;

    int result = i2c_write_timeout_us(device->i2c, device->address, buffer, sizeof(buffer), false, INA226_I2C_TIMEOUT_US);

    return result == sizeof(buffer) ? INA226_OK : INA226_ERROR_I2C;
}

static ina226_status_t ina226_read_register(ina226_t *device, uint8_t reg, uint16_t *value)
{
    uint8_t buffer[2];

    int result = i2c_write_timeout_us(device->i2c, device->address, &reg, 1, true, INA226_I2C_TIMEOUT_US);

    if (result != 1)
    {
        return INA226_ERROR_I2C;
    }

    result = i2c_read_timeout_us(device->i2c, device->address, buffer, sizeof(buffer), false, INA226_I2C_TIMEOUT_US);

    if (result != sizeof(buffer))
    {
        return INA226_ERROR_I2C;
    }

    *value = ((uint16_t)buffer[0] << 8) | buffer[1];

    return INA226_OK;
}

/*
 * Configures the INA226 calibration register.
 *
 * The current LSB is initially selected as 100 uA/bit.
 * The effective current LSB is recalculated using the actual
 * calibration register value to account for integer rounding.
 */

static ina226_status_t ina226_configure_calibration(ina226_t *device, float shunt_resistance)
{
    float calibration = INA226_CALIBRATION_FACTOR / (INA226_CURRENT_LSB * shunt_resistance);

    if (!isfinite(calibration) || calibration < 1.0f || calibration > 65535.0f)
    {
        return INA226_ERROR_INVALID_ARGUMENT;
    }

    uint16_t calibration_register = (uint16_t)lroundf(calibration);

    if (calibration_register == 0)
    {
        return INA226_ERROR_INVALID_ARGUMENT;
    }

    ina226_status_t status = ina226_write_register(device, INA226_REG_CALIBRATION, calibration_register);

    if (status != INA226_OK)
    {
        return status;
    }

    device->current_lsb = INA226_CALIBRATION_FACTOR / ((float)calibration_register * shunt_resistance);

    return INA226_OK;
}

static uint16_t ina226_build_configuration(const ina226_config_t *config, uint16_t mode)
{
    return ((uint16_t)config->averaging << INA226_AVERAGING_SHIFT) |
           ((uint16_t)config->bus_conversion_time << INA226_BUS_TIME_SHIFT) |
           ((uint16_t)config->shunt_conversion_time << INA226_SHUNT_TIME_SHIFT) |
           mode;
}

static bool ina226_valid_config(const ina226_config_t *config)
{
    return config != NULL &&
           config->shunt_resistance_ohms > 0.0f &&
           isfinite(config->shunt_resistance_ohms) &&
           config->voltage_gain > 0.0f &&
           isfinite(config->voltage_gain) &&
           isfinite(config->voltage_offset) &&
           config->averaging <= INA226_AVERAGING_1024 &&
           config->bus_conversion_time <= INA226_CONVERSION_TIME_8244US &&
           config->shunt_conversion_time <= INA226_CONVERSION_TIME_8244US;
}

ina226_status_t ina226_init(ina226_t *device, i2c_inst_t *i2c, uint8_t address, const ina226_config_t *config)
{
    if (device == NULL || i2c == NULL || address > 0x7F)
    {
        return INA226_ERROR_INVALID_ARGUMENT;
    }

    device->initialized = false;
    device->i2c = i2c;
    device->address = address;
    device->config = config != NULL ? *config : default_config;

    if (!ina226_valid_config(&device->config))
    {
        return INA226_ERROR_INVALID_ARGUMENT;
    }

    uint16_t manufacturer_id;
    uint16_t die_id;

    if (ina226_read_register(device, INA226_REG_MANUFACTURER_ID, &manufacturer_id) != INA226_OK ||
        ina226_read_register(device, INA226_REG_DIE_ID, &die_id) != INA226_OK)
    {
        return INA226_ERROR_I2C;
    }

    if (manufacturer_id != INA226_MANUFACTURER_ID || die_id != INA226_DIE_ID)
    {
        return INA226_ERROR_DEVICE;
    }

    device->configuration_register = ina226_build_configuration(&device->config, INA226_MODE_POWER_DOWN);
    if (ina226_write_register(device, INA226_REG_CONFIGURATION, device->configuration_register) != INA226_OK)
    {
        return INA226_ERROR_I2C;
    }

    ina226_status_t status = ina226_configure_calibration(device, device->config.shunt_resistance_ohms);
    if (status != INA226_OK)
    {
        return status;
    }

    device->initialized = true;

    return INA226_OK;
}

ina226_status_t ina226_start_conversion(ina226_t *device)
{
    if (device == NULL)
    {
        return INA226_ERROR_INVALID_ARGUMENT;
    }

    if (!device->initialized)
    {
        return INA226_ERROR_NOT_INITIALIZED;
    }

    uint16_t configuration = ina226_build_configuration(&device->config, INA226_MODE_TRIGGERED);

    return ina226_write_register(device, INA226_REG_CONFIGURATION, configuration);
}

ina226_status_t ina226_conversion_ready(ina226_t *device, bool *ready)
{
    if (device == NULL || ready == NULL)
    {
        return INA226_ERROR_INVALID_ARGUMENT;
    }

    if (!device->initialized)
    {
        return INA226_ERROR_NOT_INITIALIZED;
    }

    uint16_t value;

    ina226_status_t status = ina226_read_register(device, INA226_REG_MASK_ENABLE, &value);

    if (status != INA226_OK)
    {
        return status;
    }

    *ready = (value & INA226_CONVERSION_READY_FLAG) != 0;

    return INA226_OK;
}

ina226_status_t ina226_read_measurement(ina226_t *device, ina226_measurement_t *measurement)
{
    if (device == NULL || measurement == NULL)
    {
        return INA226_ERROR_INVALID_ARGUMENT;
    }

    if (!device->initialized)
    {
        return INA226_ERROR_NOT_INITIALIZED;
    }

    uint16_t bus_raw;
    uint16_t shunt_raw;
    uint16_t power_raw;

    ina226_status_t status = ina226_read_register(device, INA226_REG_BUS_VOLTAGE, &bus_raw);

    if (status != INA226_OK)
    {
        return status;
    }

    status = ina226_read_register(device, INA226_REG_SHUNT_VOLTAGE, &shunt_raw);

    if (status != INA226_OK)
    {
        return status;
    }

    status = ina226_read_register(device, INA226_REG_POWER, &power_raw);

    if (status != INA226_OK)
    {
        return status;
    }

    float bus_voltage = (float)bus_raw * INA226_BUS_VOLTAGE_LSB;
    float shunt_voltage = (float)(int16_t)shunt_raw * INA226_SHUNT_VOLTAGE_LSB;

    measurement->bus_voltage = bus_voltage * device->config.voltage_gain + device->config.voltage_offset;
    measurement->shunt_voltage = shunt_voltage;
    measurement->current = shunt_voltage / device->config.shunt_resistance_ohms;
    measurement->power = (float)power_raw * device->current_lsb * 25.0f;

    return INA226_OK;
}

ina226_status_t ina226_set_voltage_calibration(ina226_t *device, float gain, float offset)
{
    if (device == NULL || !isfinite(gain) || gain <= 0.0f || !isfinite(offset))
    {
        return INA226_ERROR_INVALID_ARGUMENT;
    }

    if (!device->initialized)
    {
        return INA226_ERROR_NOT_INITIALIZED;
    }

    device->config.voltage_gain = gain;
    device->config.voltage_offset = offset;

    return INA226_OK;
}

ina226_status_t ina226_set_shunt_resistance(ina226_t *device, float resistance_ohms)
{
    if (device == NULL || !isfinite(resistance_ohms) || resistance_ohms <= 0.0f)
    {
        return INA226_ERROR_INVALID_ARGUMENT;
    }

    if (!device->initialized)
    {
        return INA226_ERROR_NOT_INITIALIZED;
    }

    ina226_status_t status = ina226_configure_calibration(device, resistance_ohms);
    if (status != INA226_OK)
    {
        return status;
    }

    device->config.shunt_resistance_ohms = resistance_ohms;

    return INA226_OK;
}

const char *ina226_status_string(ina226_status_t status)
{
    switch (status)
    {
    case INA226_OK:
        return "OK";

    case INA226_ERROR_INVALID_ARGUMENT:
        return "Invalid argument";

    case INA226_ERROR_I2C:
        return "I2C communication error";

    case INA226_ERROR_DEVICE:
        return "INA226 identification failed";

    case INA226_ERROR_NOT_INITIALIZED:
        return "Device not initialized";

    default:
        return "Unknown error";
    }
}
