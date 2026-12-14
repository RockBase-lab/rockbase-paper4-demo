# Contributing / 参与贡献

Thank you for helping improve the RockBase-iot NM-EPD-420-BW reference demo. Bug reports,
documentation fixes and focused pull requests are welcome.

感谢你参与改进 RockBase-iot NM-EPD-420-BW 参考 Demo。欢迎提交问题报告、文档修正和范围清晰的
Pull Request。

## Before opening an issue / 提交 Issue 前

Please include the following information when reporting a problem:

- the exact device model and hardware revision;
- the ESP-IDF version (`idf.py --version`);
- the build or runtime log with credentials, Wi-Fi names, MAC addresses and
  other personal data removed;
- the smallest sequence of steps that reproduces the problem;
- whether the issue occurs on USB power, battery power or both.

提交问题时，请提供准确的设备型号和硬件版本、ESP-IDF 版本、去除凭据和个人信息后的
日志、最短复现步骤，以及问题发生在 USB 供电、电池供电还是两种情况下。

## Pull requests / 代码贡献

1. Keep each pull request focused on one change.
2. Build from a clean checkout with ESP-IDF 5.5.4.
3. For display or hardware changes, describe the physical device validation
   performed and attach only non-sensitive evidence.
4. Update the relevant document under `docs/` when behavior or a public API
   changes.
5. Do not commit Wi-Fi credentials, device secrets, device MAC addresses or
   serial numbers, raw flash backups, captured audio or generated `sdkconfig`
   and build directories. Redact them from serial logs before committing.
6. Preserve existing copyright, license and third-party notices. Only add code,
   fonts, artwork or other assets that may be redistributed under a documented
   compatible license, and record their source and license in
   `THIRD_PARTY_NOTICES.md` when required.
7. Use RockBase-iot product names only to identify compatible hardware; do not
   imply endorsement or ownership by RockBase-iot. By submitting a contribution,
   you confirm that you have the right to license it under this project's MIT
   License.

请保持每个 Pull Request 只解决一个明确问题；使用 ESP-IDF 5.5.4 从干净
环境构建；涉及屏幕或硬件时说明真机验证情况；行为或公开 API 变化时同步更新
`docs/`；严禁提交 Wi-Fi 凭据、设备密钥、设备 MAC 地址与序列号、原始 Flash 备份、
录音、生成的 `sdkconfig` 或构建目录，串口日志入库前必须先脱敏；必须保留现有版权、
许可证和第三方声明。新增代码、字体、
图像或其他素材前，确认其可按已记录的兼容许可证再分发；必要时在
`THIRD_PARTY_NOTICES.md` 中记录来源与许可证。RockBase-iot 产品名称仅用于标识
兼容硬件，不得暗示 RockBase-iot 认可本工程或拥有本工程版权。提交贡献即确认拥有
按本项目 MIT License 授权该贡献的权利。

## Validation / 验证

```bash
idf.py set-target esp32s3
idf.py build
idf.py size
```

Do not flash hardware solely to validate a documentation-only change. If a
hardware write is necessary, confirm that the target is the black-and-white
NM-EPD-420-BW and use its exact serial port.

仅修改文档时无需为了验证而烧录设备。如确需写入硬件，请先确认目标是黑白墨水屏版
NM-EPD-420-BW，并使用该设备的准确串口。
