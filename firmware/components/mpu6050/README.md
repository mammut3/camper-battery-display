# mpu6050 (patched copy of ESPHome's component)

ESPHome's `mpu6050` component, copied from ESPHome 2026.11.3, with one change in
`mpu6050.cpp`: the WHO_AM_I check also accepts `0x74`, the ID many clone MPU6050 chips on
GY-521 boards report. Everything else is unchanged.

License: the C++ files are under the GNU GPL v3 and the Python files under the MIT license,
as in ESPHome (https://github.com/esphome/esphome). They are not covered by this repo's
own MIT license.
