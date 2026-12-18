# Kutegram Quick — Aurora OS notes

## Эмулятор

- Не останавливать эмулятор (`sfdk emulator stop`) во время работы — он должен оставаться запущенным.
- Устройство: `Aurora OS эмулятор 5.2.1.200` (`defaultuser@127.0.0.1:2223`).

## Сборка и установка

- Всегда собирать **обе** архитектуры: x86_64 для эмулятора и armv7hl для реального устройства.
- Использовать **раздельные каталоги сборки** для архитектур; при смене архитектуры в одном каталоге `make` может не пересобрать объекты и упаковать бинарник неверной архитектуры.
- Сборка RPM в Docker-образе `aurora-build-tools-sprainbrains:5.2.1.200`:
  ```bash
  docker run --rm -u 1000:1000 \
    -v /home/sprainbrains/Work/Git:/workspace \
    -w /workspace/quick-build-aurora -e HOME=/tmp \
    aurora-build-tools-sprainbrains:5.2.1.200 \
    apptool build --x64 --nosign --novalidate \
    --srcdir=/workspace/quick --dstdir=/workspace/quick-build-aurora

  docker run --rm -u 1000:1000 \
    -v /home/sprainbrains/Work/Git:/workspace \
    -w /workspace/quick-build-aurora-arm32 -e HOME=/tmp \
    aurora-build-tools-sprainbrains:5.2.1.200 \
    apptool build --arm32 --nosign --novalidate \
    --srcdir=/workspace/quick --dstdir=/workspace/quick-build-aurora-arm32
  ```
- Результаты:
  - эмулятор: `/home/sprainbrains/Work/Git/quick-build-aurora/RPMS/moe.crx.Kutegram-1.5.0-1.x86_64.rpm`;
  - реальное устройство: `/home/sprainbrains/Work/Git/quick-build-aurora-arm32/RPMS/moe.crx.Kutegram-1.5.0-1.armv7hl.rpm`.
- Перед установкой каждый RPM подписать и проверить (`apptool sign`, `rpm-validator -p regular`) в его каталоге сборки.
- Установка на эмулятор **только с `--keepUserData`**, иначе `sfdk deploy` очищает данные приложения (включая сессию Telegram):
  ```bash
  ~/AuroraOS/bin/sfdk -c "device=Aurora OS эмулятор 5.2.1.200" \
    deploy --sdk --silent --keepUserData -- \
    /home/sprainbrains/Work/Git/quick-build-aurora/RPMS/moe.crx.Kutegram-1.5.0-1.x86_64.rpm
  ```

## Пути данных на Авроре

- Сессия: `~/.config/moe.crx/Kutegram/Kutegram_user_session.ini` (`QStandardPaths::AppConfigLocation`).
- Данные (аватары/фото): `~/.local/share/moe.crx/Kutegram` (`QStandardPaths::AppDataLocation`).
- Кэш: `~/.cache/moe.crx/Kutegram` (`QStandardPaths::CacheLocation`).
- `OrganizationName=moe.crx`, `ApplicationName=Kutegram` должны совпадать с `.desktop`.
