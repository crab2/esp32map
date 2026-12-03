# Third-Party Licenses & Notices

This repository incorporates or links against the following third-party software and assets:

1. **Noto Sans CJK SC** (`firmware/src/ui/font_cjk_20.c` generated subset)
   - License: SIL Open Font License 1.1 (OFL-1.1)
   - Source: https://github.com/notofonts/noto-cjk

2. **Espressif `esp_lcd_st77916` Driver** (`firmware/src/bsp/esp_lcd_st77916.h`, `esp_lcd_st77916.c`)
   - Copyright (c) 2023 Espressif Systems (Shanghai) CO LTD
   - License: Apache License 2.0

3. **LVGL (Light and Versatile Graphics Library)**
   - License: MIT License
   - Source: https://github.com/lvgl/lvgl

4. **NimBLE-Arduino**
   - License: Apache License 2.0
   - Source: https://github.com/h2zero/NimBLE-Arduino

5. **AutoNavi (AMap / 高德地图) iOS SDK (`AMapNavi-NO-IDFA`, `AMapSearch-NO-IDFA`, `AMapFoundation-NO-IDFA`)**
   - Fetched dynamically at build time via CocoaPods; not redistributed in this repository.
   - Copyright © AutoNavi. Subject to AutoNavi Open Platform Terms of Service (https://lbs.amap.com/).
