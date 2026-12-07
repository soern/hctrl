# BME280 — Data Readout, Output Compensation, and Trimming Parameters

Source: Bosch Sensortec, BME280 datasheet, document number **BST-BME280-DS001-23, Revision_1.23_012022**.
Chapters covered: **Chapter 4 "Data readout" (pp. 23–25)** and **Appendix A, Chapter 8 (pp. 49–50)**.
PDF page numbers equal printed page numbers. Formulas/code transcribed as printed (minus signs normalized to ASCII `-`).

---

## 4. Data readout

To read out data after a conversion, it is strongly recommended to use a **burst read** and not address
every register individually. This will prevent a possible mix-up of bytes belonging to different
measurements and reduce interface traffic. Note that in I²C mode, even when pressure was not
measured, reading the unused registers is faster than reading temperature and humidity data
separately.

Data readout is done by starting a burst read from **0xF7 to 0xFC** (temperature and pressure) or
from **0xF7 to 0xFE** (temperature, pressure and humidity). The data are read out in an unsigned
**20-bit** format both for pressure and for temperature and in an unsigned **16-bit** format for
humidity. It is strongly recommended to use the BME280 API, available from Bosch Sensortec, for
readout and compensation. For details on memory map and interfaces, consult chapters 5 and 6
respectively.

After the uncompensated values for pressure, temperature and humidity `ut`, `up` and `uh` have been
read, the actual humidity, pressure and temperature needs to be calculated using the compensation
parameters stored in the device. The procedure is elaborated in chapter 4.2.

### 4.1 Data register shadowing

In normal mode, the timing of measurements is not necessarily synchronized to the readout by the
user. This means that new measurement results may become available while the user is reading the
results from the previous measurement. In this case, shadowing is performed in order to guarantee
data consistency. Shadowing will only work if **all data registers are read in a single burst
read**. Therefore, the user must use burst reads if he does not synchronize data readout with the
measurement cycle. Using several independent read commands may result in inconsistent data.

If a new measurement is finished and the data registers are still being read, the new measurement
results are transferred into shadow data registers. The content of shadow registers is transferred
into data registers as soon as the user ends the burst read, even if not all data registers were
read. The end of the burst read is marked by the rising edge of CSB pin in SPI case or by the
recognition of a stop condition in I2C case. After the end of the burst read, all user data
registers are updated at once.

### 4.2 Output compensation

The BME280 output consists of the ADC output values. However, each sensing element behaves
differently. Therefore, the actual pressure and temperature must be calculated using a set of
calibration parameters. The recommended calculation uses **fixed point arithmetic** (chapter
4.2.3).

In high-level languages like Matlab™ or LabVIEW™, fixed-point code may not be well supported. In
this case the **floating-point code in appendix 8.1** can be used as an alternative.

For 8-bit micro controllers, the variable size may be limited. In this case a simplified
**32 bit integer code with reduced accuracy** is given in appendix 8.2.

#### 4.2.1 Computational requirements

Overview of clock cycles needed for compensation on a 32 bit Cortex-M3 micro controller with GCC
optimization level -O2. This controller does not feature a floating point unit, thus all
floating-point calculations are emulated. Floating point is only recommended for PC applications,
where an FPU is present and these calculations are performed drastically faster.

**Table 15: Computational requirements for compensation formulas**

| Compensation of | 32 bit integer | 64 bit integer | Double precision¹ |
|---|---|---|---|
| Humidity    | ~83   | –     | ~2900 |
| Temperature | ~46   | –     | ~2400 |
| Pressure    | ~112² | ~1400 | ~5400 |

¹ Use only recommended for high-level programming languages like Matlab™ or LabVIEW™
² Use only recommended for 8-bit micro controllers

#### 4.2.2 Trimming parameter readout

The trimming parameters are programmed into the devices' non-volatile memory (NVM) during
production and cannot be altered by the customer. Each compensation word is a 16-bit signed or
unsigned integer value stored in two's complement. As the memory is organized into 8-bit words,
two words must always be combined in order to represent the compensation word. The 8-bit registers
are named `calib00…calib41` and are stored at memory addresses **0x88…0xA1** and **0xE1…0xE7**.
The corresponding compensation words are named `dig_T#` for temperature compensation related
values, `dig_P#` for pressure related values and `dig_H#` for humidity related values. The mapping
is seen in Table 16.

**Table 16: Compensation parameter storage, naming and data type**

| Register Address | Register content | Data type |
|---|---|---|
| 0x88 / 0x89        | dig_T1 [7:0] / [15:8]   | unsigned short |
| 0x8A / 0x8B        | dig_T2 [7:0] / [15:8]   | signed short |
| 0x8C / 0x8D        | dig_T3 [7:0] / [15:8]   | signed short |
| 0x8E / 0x8F        | dig_P1 [7:0] / [15:8]   | unsigned short |
| 0x90 / 0x91        | dig_P2 [7:0] / [15:8]   | signed short |
| 0x92 / 0x93        | dig_P3 [7:0] / [15:8]   | signed short |
| 0x94 / 0x95        | dig_P4 [7:0] / [15:8]   | signed short |
| 0x96 / 0x97        | dig_P5 [7:0] / [15:8]   | signed short |
| 0x98 / 0x99        | dig_P6 [7:0] / [15:8]   | signed short |
| 0x9A / 0x9B        | dig_P7 [7:0] / [15:8]   | signed short |
| 0x9C / 0x9D        | dig_P8 [7:0] / [15:8]   | signed short |
| 0x9E / 0x9F        | dig_P9 [7:0] / [15:8]   | signed short |
| 0xA1               | dig_H1 [7:0]            | unsigned char |
| 0xE1 / 0xE2        | dig_H2 [7:0] / [15:8]   | signed short |
| 0xE3               | dig_H3 [7:0]            | unsigned char |
| 0xE4 / 0xE5[3:0]   | dig_H4 [11:4] / [3:0]   | signed short |
| 0xE5[7:4] / 0xE6   | dig_H5 [3:0] / [11:4]   | signed short |
| 0xE7               | dig_H6                  | signed char |

> Note the dig_H4/dig_H5 bit-splicing: `dig_H4` = `0xE4` in bits [11:4] and low nibble of `0xE5`
> in bits [3:0]; `dig_H5` = high nibble of `0xE5` in bits [3:0] and `0xE6` in bits [11:4].
> See also chapter 5 memory map (register descriptions).

#### 4.2.3 Compensation formulas

It is strongly advised to use the API available from Bosch Sensortec to perform readout and
compensation. If this is not wanted, the code below can be applied at the user's risk. Both
pressure and temperature values are expected to be received in 20 bit format, positive, stored in
a 32 bit signed integer. Humidity is expected to be received in 16 bit format, positive, stored in
a 32 bit signed integer.

- The variable `t_fine` (signed 32 bit) carries a fine resolution temperature value over to the
  pressure and humidity compensation formula and could be implemented as a global variable.
- The data type "BME280_S32_t" should define a 32 bit signed integer variable type and can usually
  be defined as "long signed int".
- The data type "BME280_U32_t" should define a 32 bit unsigned integer variable type and can
  usually be defined as "long unsigned int".
- For best possible calculation accuracy in pressure, **64 bit integer support is needed**. If
  this is not possible on your platform, see appendix 8.2 for a 32 bit alternative.
- The data type "BME280_S64_t" should define a 64 bit signed integer variable type, which on most
  supporting platforms can be defined as "long long signed int".
- The revision of the code is **rev.1.1**.

```c
// Returns temperature in DegC, resolution is 0.01 DegC. Output value of "5123" equals 51.23 DegC.
// t_fine carries fine temperature as global value
BME280_S32_t t_fine;
BME280_S32_t BME280_compensate_T_int32(BME280_S32_t adc_T)
{
    BME280_S32_t var1, var2, T;
    var1 = ((((adc_T>>3) - ((BME280_S32_t)dig_T1<<1))) * ((BME280_S32_t)dig_T2)) >> 11;
    var2 = (((((adc_T>>4) - ((BME280_S32_t)dig_T1)) * ((adc_T>>4) - ((BME280_S32_t)dig_T1)))
            >> 12) * ((BME280_S32_t)dig_T3)) >> 14;
    t_fine = var1 + var2;
    T = (t_fine * 5 + 128) >> 8;
    return T;
}

// Returns pressure in Pa as unsigned 32 bit integer in Q24.8 format (24 integer bits and 8
// fractional bits).
// Output value of "24674867" represents 24674867/256 = 96386.2 Pa = 963.862 hPa
BME280_U32_t BME280_compensate_P_int64(BME280_S32_t adc_P)
{
    BME280_S64_t var1, var2, p;
    var1 = ((BME280_S64_t)t_fine) - 128000;
    var2 = var1 * var1 * (BME280_S64_t)dig_P6;
    var2 = var2 + ((var1*(BME280_S64_t)dig_P5)<<17);
    var2 = var2 + (((BME280_S64_t)dig_P4)<<35);
    var1 = ((var1 * var1 * (BME280_S64_t)dig_P3)>>8) + ((var1 * (BME280_S64_t)dig_P2)<<12);
    var1 = (((((BME280_S64_t)1)<<47)+var1))*((BME280_S64_t)dig_P1)>>33;
    if (var1 == 0)
    {
        return 0; // avoid exception caused by division by zero
    }
    p = 1048576-adc_P;
    p = (((p<<31)-var2)*3125)/var1;
    var1 = (((BME280_S64_t)dig_P9) * (p>>13) * (p>>13)) >> 25;
    var2 = (((BME280_S64_t)dig_P8) * p) >> 19;
    p = ((p + var1 + var2) >> 8) + (((BME280_S64_t)dig_P7)<<4);
    return (BME280_U32_t)p;
}

// Returns humidity in %RH as unsigned 32 bit integer in Q22.10 format (22 integer and 10
// fractional bits).
// Output value of "47445" represents 47445/1024 = 46.333 %RH
BME280_U32_t bme280_compensate_H_int32(BME280_S32_t adc_H)
{
    BME280_S32_t v_x1_u32r;
    v_x1_u32r = (t_fine - ((BME280_S32_t)76800));
    v_x1_u32r = (((((adc_H << 14) - (((BME280_S32_t)dig_H4) << 20) - (((BME280_S32_t)dig_H5) *
                v_x1_u32r)) + ((BME280_S32_t)16384)) >> 15) * (((((((v_x1_u32r *
                ((BME280_S32_t)dig_H6)) >> 10) * (((v_x1_u32r * ((BME280_S32_t)dig_H3)) >> 11) +
                ((BME280_S32_t)32768))) >> 10) + ((BME280_S32_t)2097152)) * ((BME280_S32_t)dig_H2) +
                8192) >> 14));
    v_x1_u32r = (v_x1_u32r - (((((v_x1_u32r >> 15) * (v_x1_u32r >> 15)) >> 7) *
                ((BME280_S32_t)dig_H1)) >> 4));
    v_x1_u32r = (v_x1_u32r < 0 ? 0 : v_x1_u32r);
    v_x1_u32r = (v_x1_u32r > 419430400 ? 419430400 : v_x1_u32r);
    return (BME280_U32_t)(v_x1_u32r>>12);
}
```

---

## 8. Appendix A: Alternative compensation formulas

### 8.1 Compensation formulas in double precision floating point

It is strongly advised to use the API available from Bosch Sensortec to perform readout and
compensation. If this is not wanted, the code below can be applied at the user's risk. Both
pressure and temperature values are expected to be received in 20 bit format, positive, stored in
a 32 bit signed integer. Humidity is expected to be received in 16 bit format, positive, stored in
a 32 bit signed integer.

- The variable `t_fine` (signed 32 bit) carries a fine resolution temperature value over to the
  pressure compensation formula and could be implemented as a global variable.
- The data type "BME280_S32_t" should define a 32 bit signed integer variable type and could
  usually be defined as "long signed int".
- The revision of the code is **rev. 1.1** (pressure and temperature) and **rev. 1.0** (humidity).
- Compensating the measurement value with double precision gives the best possible accuracy but is
  only recommended for PC applications.

```c
// Returns temperature in DegC, double precision. Output value of "51.23" equals 51.23 DegC.
// t_fine carries fine temperature as global value
BME280_S32_t t_fine;
double BME280_compensate_T_double(BME280_S32_t adc_T)
{
    double var1, var2, T;
    var1 = (((double)adc_T)/16384.0 - ((double)dig_T1)/1024.0) * ((double)dig_T2);
    var2 = ((((double)adc_T)/131072.0 - ((double)dig_T1)/8192.0) *
            (((double)adc_T)/131072.0 - ((double)dig_T1)/8192.0)) * ((double)dig_T3);
    t_fine = (BME280_S32_t)(var1 + var2);
    T = (var1 + var2) / 5120.0;
    return T;
}

// Returns pressure in Pa as double. Output value of "96386.2" equals 96386.2 Pa = 963.862 hPa
double BME280_compensate_P_double(BME280_S32_t adc_P)
{
    double var1, var2, p;
    var1 = ((double)t_fine/2.0) - 64000.0;
    var2 = var1 * var1 * ((double)dig_P6) / 32768.0;
    var2 = var2 + var1 * ((double)dig_P5) * 2.0;
    var2 = (var2/4.0)+(((double)dig_P4) * 65536.0);
    var1 = (((double)dig_P3) * var1 * var1 / 524288.0 + ((double)dig_P2) * var1) / 524288.0;
    var1 = (1.0 + var1 / 32768.0)*((double)dig_P1);
    if (var1 == 0.0)
    {
        return 0; // avoid exception caused by division by zero
    }
    p = 1048576.0 - (double)adc_P;
    p = (p - (var2 / 4096.0)) * 6250.0 / var1;
    var1 = ((double)dig_P9) * p * p / 2147483648.0;
    var2 = p * ((double)dig_P8) / 32768.0;
    p = p + (var1 + var2 + ((double)dig_P7)) / 16.0;
    return p;
}

// Returns humidity in %rH as as double. Output value of "46.332" represents 46.332 %rH
double bme280_compensate_H_double(BME280_S32_t adc_H);
{
    double var_H;
    var_H = (((double)t_fine) - 76800.0);
    var_H = (adc_H - (((double)dig_H4) * 64.0 + ((double)dig_H5) / 16384.0 *
            var_H)) * (((double)dig_H2) / 65536.0 * (1.0 + ((double)dig_H6) /
            67108864.0 * var_H * (1.0 + ((double)dig_H3) / 67108864.0 * var_H)));
    var_H = var_H * (1.0 - ((double)dig_H1) * var_H / 524288.0);
    if (var_H > 100.0)
        var_H = 100.0;
    else if (var_H < 0.0)
        var_H = 0.0;
    return var_H;
}
```

*(Note: the trailing semicolon after the `bme280_compensate_H_double` parameter list is as printed
in the datasheet — a typographical error; it should be a comma or nothing.)*

### 8.2 Pressure compensation in 32 bit fixed point

It is strongly advised to use the API available from Bosch Sensortec to perform readout and
compensation. If this is not wanted, the code below can be applied at the user's risk. Both
pressure and temperature values are expected to be received in 20 bit format, positive, stored in
a 32 bit signed integer.

- The variable `t_fine` (signed 32 bit) carries a fine resolution temperature value over to the
  pressure compensation formula and could be implemented as a global variable.
- The data type "BME280_S32_t" should define a 32 bit signed integer variable type and can usually
  be defined as "long signed int".
- The data type "BME280_U32_t" should define a 32 bit unsigned integer variable type and can
  usually be defined as "long unsigned int".
- Compensating the pressure value with 32 bit integer has an accuracy of typically 1 Pa
  (1-sigma). At high filter levels this adds a significant amount of noise to the output values
  and reduces their resolution.

```c
// Returns temperature in DegC, resolution is 0.01 DegC. Output value of "5123" equals 51.23 DegC.
// t_fine carries fine temperature as global value
BME280_S32_t t_fine;
BME280_S32_t BME280_compensate_T_int32(BME280_S32_t adc_T)
{
    BME280_S32_t var1, var2, T;
    var1 = ((((adc_T>>3) - ((BME280_S32_t)dig_T1<<1))) * ((BME280_S32_t)dig_T2)) >> 11;
    var2 = (((((adc_T>>4) - ((BME280_S32_t)dig_T1)) * ((adc_T>>4) - ((BME280_S32_t)dig_T1)))
            >> 12) * ((BME280_S32_t)dig_T3)) >> 14;
    t_fine = var1 + var2;
    T = (t_fine * 5 + 128) >> 8;
    return T;
}

// Returns pressure in Pa as unsigned 32 bit integer. Output value of "96386" equals 96386 Pa
// = 963.86 hPa
BME280_U32_t BME280_compensate_P_int32(BME280_S32_t adc_P)
{
    BME280_S32_t var1, var2;
    BME280_U32_t p;
    var1 = (((BME280_S32_t)t_fine)>>1) - (BME280_S32_t)64000;
    var2 = (((var1>>2) * (var1>>2)) >> 11 ) * ((BME280_S32_t)dig_P6);
    var2 = var2 + ((var1*((BME280_S32_t)dig_P5))<<1);
    var2 = (var2>>2)+(((BME280_S32_t)dig_P4)<<16);
    var1 = (((dig_P3 * (((var1>>2) * (var1>>2)) >> 13 )) >> 3) + ((((BME280_S32_t)dig_P2) *
            var1)>>1))>>18;
    var1 =((((32768+var1))*((BME280_S32_t)dig_P1))>>15);
    if (var1 == 0)
    {
        return 0; // avoid exception caused by division by zero
    }
    p = (((BME280_U32_t)(((BME280_S32_t)1048576)-adc_P)-(var2>>12)))*3125;
    if (p < 0x80000000)
    {
        p = (p << 1) / ((BME280_U32_t)var1);
    }
    else
    {
        p = (p / (BME280_U32_t)var1) * 2;
    }
    var1 = (((BME280_S32_t)dig_P9) * ((BME280_S32_t)(((p>>3) * (p>>3))>>13)))>>12;
    var2 = (((BME280_S32_t)(p>>2)) * ((BME280_S32_t)dig_P8))>>13;
    p = (BME280_U32_t)((BME280_S32_t)p + ((var1 + var2 + dig_P7) >> 4));
    return p;
}
```