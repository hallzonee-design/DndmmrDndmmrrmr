# CYD Internet Radio + Bluetooth

Интернет-радио для **Cheap Yellow Display** (ESP32-2432S028) с выводом звука в **Bluetooth-наушники**.

## Возможности

- Стриминг интернет-радиостанций
- Вывод звука через Bluetooth A2DP (наушники / колонка)
- Крупные сенсорные кнопки
- Список станций
- Регулировка громкости
- WiFi-настройка через портал (`CYD-Radio`)

## Железо

- Плата: ESP32-2432S028 (CYD 2.8")
- Наушники / колонка с Bluetooth
- Питание: USB 5V

## Прошивка

### Готовый .bin (GitHub Actions)

1. Залей репозиторий на GitHub
2. Actions → Build → скачай артефакт `cyd-internet-radio.bin`
3. Прошей через [ESP Web Tools](https://espressif.github.io/esp-web-tools/) или esptool:

```bash
esptool.py --chip esp32 --port COMx write_flash 0x1000 cyd-internet-radio.bin
```

### Сборка локально

```bash
pio run -e cyd
pio run -e cyd -t upload
```

## Первый запуск

1. Включи плату
2. Подключись к WiFi-точке `CYD-Radio`
3. Открой `192.168.4.1` и введи свой WiFi
4. На наушниках найди устройство `CYD-Radio` и подключись
5. Наслаждайся

## Станции

Станции прописаны в `src/main.cpp` (массив `stations[]`).  
Можешь заменить на любые свои URL (MP3/AAC).

## Примечания

- Некоторые AAC-потоки могут требовать другой декодер
- Калибровка тача может отличаться на клонах — поправь `map()` в `handleTouch()`
- Для лучшего звука можно добавить внешний I2S DAC, но для Bluetooth это не обязательно

## Лицензия

MIT
