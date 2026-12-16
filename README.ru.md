# Malvina: машина и ОС для плат Karabas

[English version](README.md)

Malvina — свой компьютер со своей операционной системой, собранный внутри ПЛИС плат Karabas (Xilinx Spartan-6
XC6SLX25). Ни с чем не совместима, и это нарочно: всё — от регистров железа до программ — сделано под одну цель,
красивая картинка и быстрые окна на скромном железе.

![Рабочий стол](docs/book/img/ru/desktop.png)

- **Машина:** процессор TG68K (68000) на 25 МГц в 4 МБ SRAM; видеоускоритель в 32 МБ SDRAM: композитор на 8
  аппаратных окон с прозрачностью и тенями, спрайты, блиттер; 800 × 600, 60 Гц по HDMI; звуковые голоса, MIDI, две
  карты SD, часы, Wi-Fi (ESP8266 и ZiFi32).
- **Malvina OS:** вытесняющая многозадачность, процессы, общие библиотеки по слотам, рабочий стол с окнами, меню и
  Dock, файлы на FAT, терминал с оболочкой и привычными командами, `mc`, редактор, программы (Файлы, Блокнот,
  Рисовалка, Часы, проигрыватель, игры, IRC, клиент Audius), Бейсик и Lua с окнами, TLS, русский и английский.
- **SDK:** программы на C собираются на ПК (gcc для 68000, picolibc), эмулятор совпадает с ПЛИС точка в точку,
  шаблон программы ОС, тесты за секунды.

Состояние: собрана для **Karabas Mini G**, **Mini** (до rev.G) и **Go**; на плате пока проверена только на Mini G. Go выводит картинку на свой выход VGA.

## Как начать

1. Скопируйте `src/malvina.kg` на карту SD, где лежат другие ядра.
2. Положите образ диска на карту как `/malvina/disk.img` (его делает `sdk/tests/o6demo/mk_o6_img.sh`, см. ниже).
3. Выберите Malvina в меню ядер.

## Книга

Всё подробно — в книге на русском и английском: руководство пользователя, Бейсик и Lua, машина и её регистры, ОС,
справочник API, SDK, сборка. Исходники — `docs/book/{ru,en}`; `make -C sdk book` делает
`build/book/malvina-ru.pdf` и `malvina-en.pdf` (нужны pandoc, Google Chrome, graphviz).

## Сборка

```
git clone --recursive https://github.com/andykarpov/karabas-go-core-malvina
make -C sdk check CHECK_J=3          # SDK, ОС, все тесты в эмуляторе
sdk/tests/o6demo/mk_o6_img.sh        # образ диска: build/o6board/malvina_o6demo.img
make -C src minig                    # ядро ПЛИС (Xilinx ISE 14.7): src/malvina.kg
```

Что поставить — в книге, главы «SDK» и «Сборка».

## Лицензия и исходники

Свой код Malvina (RTL, ОС, SDK, программы, инструменты, книга) — под GNU GPL 3.0 ([LICENSE](LICENSE)). Чужой код
сохраняет свои лицензии; список — в приложении книги и в [sdk/THIRD_PARTY.md](sdk/THIRD_PARTY.md): среди прочего
TG68K (LGPL 3), передатчик HDMI zhdmi (GPL 3, в подмодуле `modules`), picolibc, FatFs, BearSSL, Lua, micromod,
TJpgDec, Musashi, шрифты Liberation и DejaVu.
