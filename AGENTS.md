# AGENTS.md: firmware AYANEO Slide (board `AS01`)

Tài liệu nền cho việc patch, sửa lỗi và mod firmware của AYANEO Slide. Repo có hai gói firmware gốc: **BIOS** (AMI Aptio V, AMD Phoenix FP7) và **EC** (nhân 8051, họ ITE IT557xE theo header script **[I]**, mã chip thực **[U]**).

Mức độ tin cậy của mỗi thông tin:

- **[V]** (verified) dựa trên byte, mã máy hoặc kết quả công cụ trên file trong repo. Có thể là kết quả phân tích trước đây. Cần đối chiếu lại phần định sửa. **[V, dump]** nghĩa là đọc từ dump BIOS 32G hoặc dump EC của một máy thật; dump không nằm trong repo và máy khác có thể khác.
- **[I]** (inferred) là suy luận từ bằng chứng, chưa chứng minh.
- **[U]** (unknown) là phần chưa biết. Không được coi là đúng khi viết patch.

Dòng không có nhãn: lấy từ mã, công cụ hoặc tài liệu hãng nhưng chưa được đối chiếu độc lập. Đọc lại byte hoặc mã trước khi dựa vào đó để patch.

Phân tích tĩnh, cộng dump BIOS (bản 32G) và dump EC từ máy thật. **Ngày 24/12/2026, người dùng đã nạp EC sửa (mục 5.10) lên một máy thật, máy bật lại được. BIOS chưa flash lần nào.** [V] trên file chỉ áp dụng cho đúng SHA-256 ở mục 2. Offset file bắt đầu từ 0. Khoảng `[a, b)` kết thúc ngay trước b. Phân biệt offset file, CODE theo bank, XDATA, offset EC RAM và cổng I/O của host.

**Bắt đầu bằng `python3 tools/verify_stock.py` từ thư mục dự án.** Dừng nếu lỗi. Xem phạm vi kiểm tra ở mục 6. Không chạy BAT, EFI hoặc NSH để kiểm tra file.

---

## 1. Quy tắc bắt buộc

1. **Không sửa file gốc của hãng.** Copy ra nơi khác, patch bản copy, giữ bản gốc để diff. Đối chiếu hash ở mục 2 trước khi bắt đầu. Với dump riêng, lưu SHA-256 riêng, kiểm tra lại bố cục và từng bản sao trước khi áp dụng offset.
2. **Không flash khi người dùng chưa yêu cầu rõ ràng.** Flash sai có thể làm máy không khởi động được.
3. **Phải có đường cứu trước khi flash bản mod:** dump SPI 32 MiB của chính máy đó (đọc hai lần, hash phải trùng), dump EC, và có programmer ngoài. Giữ riêng hai lần đọc EC, so kích thước và hash. Xác minh programmer hỗ trợ đúng chip, điện áp và cách phục hồi từng loại. Dump BIOS chứa NVRAM và **khóa sản phẩm Windows** của máy (mục 4.1) **[V, dump]**. Giữ kín, không commit, không in khóa ra log. Hash trùng chưa loại trừ hai lần đọc sai giống nhau. Dump EC của máy đang chạy tốt **có thể khác file hãng** ở các vùng EC tự ghi (mục 5.8). Không kết luận dump hỏng chỉ vì khác hash file hãng. Script và cách đánh giá dump ở mục 3.
4. **Đúng bản RAM.** Hãng cảnh báo flash nhầm bản 16G/32G/64G thì máy không khởi động được.
5. **Patch BIOS phải sửa đủ mọi bản sao** (mục 4.2) và tính lại checksum từng bản. Sửa một bản sao là lỗi. Trên dump máy thật, các bản sao có thể khác nhau: sửa từng bản riêng, không chép byte từ bản này sang bản kia.
6. **Mỗi patch phải có:** offset, byte cũ, byte mới, lý do, mức tin cậy. Ghi rõ bản RAM, SHA-256 đầu vào và đầu ra. Script phải kiểm tra kích thước, hash và toàn bộ byte cũ trước khi tạo file mới. Dừng nếu sai hoặc đích đã tồn tại.
7. **Mỗi lần chỉ đổi một thứ**, và ưu tiên cách không cần flash (mục 7).
8. Không flash file do `tools/ec8051.py split` tạo ra. File đó chỉ để phân tích.
9. **Không quét, dò hay ghi thử I2EC (4E/4F).** Một byte `DDh` ghi vào XDATA `0x96F0` làm EC xóa flash của chính nó, mặc định tại địa chỉ 0 (mục 5.8). Khi người dùng yêu cầu, chỉ được ghi các XDATA sau: `0x91D1` (ngưỡng sạc), `0x9187` (cờ LED), `0x9170–0x9186` và `0x91B0–0x91C6` (dữ liệu LED và byte kích hoạt). Ngoại lệ được người dùng cho phép ngày 24/12/2026: `0x91C8` và `0x1804`, chỉ trong mục `F`, phần cứu quạt kẹt của loader USB và bảng `UPHK` bản `DIRECT` (mục 4.9). Mọi địa chỉ khác đều cấm, kể cả các địa chỉ được nhắc tới ở mục 5. Ghi quá `0x91C6` hai byte là chạm cờ tắt điều khiển quạt `0x91C8`. Loader hiện tại không còn mục `F`, phần cứu quạt và bản `DIRECT`, nên không dùng ngoại lệ này: nó chỉ đọc `0x91C8` ngay trước khi nạp EC.

---

## 2. Danh mục file

Nguồn: `bios/` lấy từ gói hãng `AS01-BIOS-20240606-CN` (thư mục `AYANEO/`), `ec/` lấy từ gói `SLIDE_EC_20240628` (thư mục `EC/`). Repo chỉ giữ file cần cho phân tích và flash, tên và nội dung không đổi. Đã bỏ readme, ghi chú cập nhật và `bootia32.efi` (bootloader 32-bit).

### BIOS: `bios/{16G,32G,64G}/`

| File | Kích thước | SHA-256 |
|---|---|---|
| `16G/E.AS01_A_AYA_V.D16.M2.006.202406061707` | 32 MiB | `b42ac1fc53d93780c761d4f54142d06913b3e89fb02eb6020ac2a9cedc0f29df` |
| `32G/E.AS01_A_AYA_V.D32.M3.006.202406061711` | 32 MiB | `9e11ac5aff605d4ed5bc6d37da9e8a7f78e0d604e190fe9b47df7dfa9d9af64f` |
| `64G/E.AS01_A_AYA_V.D64.M4.006.202406061720` | 32 MiB | `0c3f2990ac983ae573441aa5eacd4eaf95df454f54a2249ae07a79e9e4033d23` |
| `AFUWINx64.exe` (AFU 5.15.02.0078) | giống nhau ở 3 thư mục | `9476498ae0bf344c3a573f3f995a621033be45fe8daff9bbcd25e4cceae72e6d` |
| `amigendrv64.sys` | giống nhau ở 3 thư mục | `ffc72f0bde21ba20aa97bee99d9e96870e5aa40cce9884e44c612757f939494f` |

- `01_start.bat` chỉ khác nhau ở tên ROM. Script gọi AFU và ROM bằng tên trong cùng thư mục, nên mỗi thư mục phải giữ đủ bốn file.
- Ghi chú cập nhật của hãng (10/06/2024): sửa hiệu năng thấp của một số game D3D11 ở mức điện thấp, và lỗi nháy màn hình hiếm gặp ở độ sáng thấp.
- AGESA: `PhoenixPI-FP8-FP7 1.0.0.1g` **[V]**.

### EC: `ec/`

| File | Kích thước | SHA-256 |
|---|---|---|
| `ITE_Eii_00_AS01_A_V02001B.T6.bin` | 131072 B | `c710986f9f89c84d27d386f3b618adbe53659239e55519199f7c3f138f4282cb` |
| `ifu.efi` (ITE Flash Utility 2.3.1a) | 106336 B | `16c0827384c6b4509799d02d7560b413642e413582591b49fd6f428896b28176` |

- Thư mục `ec/` giữ đúng bố cục gốc USB của hãng: `FEC64.NSH`, `EFI/BOOT/Startup.nsh` và `EFI/BOOT/BootX64.efi`.
- Readme của hãng: bản EC này thêm tính năng **bypass power supply** (cấp điện thẳng, không qua pin).
- Phiên bản EC đọc từ mã: `0.1B.1`, build `2024-06-27 11:58:43` **[V]**. Máy đã dump chạy đúng bản này (mục 5.9), nên phân tích EC ở mục 5 áp dụng nguyên cho máy đó **[V, dump]**.

Cả 17 file hãng trong repo có trong [stock.sha256](tools/stock.sha256), gồm cả bootloader EFI và script. Hash ghi nhận bộ file hiện có, không chứng thực nguồn tải.

### Metadata dễ gây nhầm

- Phần comment đầu `FEC64.NSH` ghi `EC_AB08_V8_3_0_0_59.bin`, 2023/12/02. Đây là comment cũ của dự án khác. Lệnh bên dưới vẫn flash đúng file AS01.
- Chuỗi `INTEL ADL` trong EC là phần sót lại từ template; ngày giờ đi kèm là thật.
- BIOS chứa một image EC Microchip ở 0x81000, có vẻ sót lại từ board tham chiếu AMD **[I]**. EC thật của máy là ITE.
- Không thấy chuỗi ASCII `AYANEO` trong ba file ROM thô **[V]**. Chuỗi DMI `AYANEO`, `SLIDE`, `AS01` nằm trong bảng SMBIOS tĩnh ở DXE FV nén, file `DAF4BF89-CE71-4917-B522-C89D32FBC59F` **[V]**.

---

## 3. Quy trình flash gốc của hãng

### BIOS (Windows, quyền admin, cắm sạc)

```
AFUWINx64 <rom> /p /b /n /k /l /x /Shutdown
```

| Cờ | Tác dụng |
|---|---|
| `/p` `/b` | ghi Main BIOS, Boot Block |
| `/n` | ghi NVRAM. Có thể mất cài đặt hiện tại **[I]** |
| `/k` `/l` | ghi mọi non-critical block, mọi ROM hole |
| `/x` | có thể bỏ qua kiểm tra ROM ID **[I]**. Không dựa vào AFU để chặn bản RAM sai |
| `/Shutdown` | tắt máy sau khi flash |

Mô tả cờ có trong chuỗi của file exe; việc ghép chữ cái với mô tả theo cách dùng AFU thông thường **[I]**. Không có `/r` (giữ SMBIOS). Sau khi máy tắt, chờ 10 phút; lần khởi động đầu lâu hơn bình thường (theo Readme).

### EC (UEFI Shell)

**Cảnh báo tự chạy [V].** `EFI/BOOT/Startup.nsh` xét lần lượt `fs0:` đến `fs8:`. Mỗi lần gặp `FEC64.NSH` lại gán biến `test`, nên ổ khớp cuối cùng được chọn. Script gọi `FEC64.NSH` không hỏi xác nhận. Không boot bộ USB này để vào shell kiểm tra hay backup.

Readme hãng mô tả USB FAT32 chứa nội dung `ec/` ở thư mục gốc, cắm sạc, F7 rồi boot USB. Hãng có nhắc thử lại nếu máy đen màn hình rồi tự khởi động lại. Không áp dụng máy móc cho lỗi ACK, lỗi ghi hoặc bản mod.

```
mm 66 DD -w 1 -io        (hai lần)
ifu ITE_Eii_00_AS01_A_V02001B.T6.bin 0
```

Hành vi của `ifu.efi`, đọc từ mã decompile:

- Gửi lệnh `DC` qua port 66h, EC trả `33h` rồi vào follow mode. Sau đó xóa, kiểm tra xóa, ghi, kiểm tra ghi theo từng block **[V]**.
- Nếu nhận byte khác `33h`, chương trình in "EC ACK Fail" và **vẫn chạy tiếp**. Nếu không có byte trả về, vòng chờ port `66h` bit 0 trong `0x43D0` không có timeout rõ ràng **[V]**.
- Không thấy kiểm tra chữ ký hay model trong routine flash 0x43D0 **[V]**. Parser ở `0x4CE0` chỉ so tham số khác 0 với kích thước làm tròn lên KiB. Script truyền `0` nên bỏ phép so này **[V]**. Kiểm tra độc lập đúng 131072 byte và đúng hash.
- **Verify lỗi thì không thử lại.** Khi kiểm tra xóa hoặc kiểm tra ghi sai, `0x43D0` gửi `FE` (hoặc `FC` nếu có `/j`) rồi thoát **[V]**. EC rời chế độ flash với ảnh ghi dở, và có thể không chạy lại được **[I]**. Phải có cách nạp ngoài trước khi flash, kể cả với file gốc.
- `ifu` đọc mã chip. Với ID `8631h`, `8632h`, `8638h`, nó tự gửi `DE` nếu không có `/e`, hoặc `DD` nếu có **[V]**. `DE` đổi `0x009F` từ `4Fh` sang `0Fh`, tức đổi vùng flash đích **[I]**. ID của AS01: **[U]**. Giữ nguyên script hãng, không thêm bớt cờ.
- **`/S` đọc flash EC ra file nhưng vẫn đưa EC vào chế độ flash.** Nhánh lưu ở `0x4CE0` mở `ITEFW.bin` bằng `wb+` (ghi đè), gửi `DC`, vẫn đi tiếp nếu sai ACK, gọi `0x2C74` (đọc ID) và `0x422C` (đọc dữ liệu), rồi gửi `FE`, hoặc `FC` nếu có `/j` **[V]**.
  - Opcode SPI trên nhánh này chỉ gồm `9F`, `AB` (chỉ khi byte ID đầu bằng 0), `04`, `05` và `0B` (Fast Read từ địa chỉ 0). Không có `06`, opcode xóa hay ghi **[V]**.
  - Số khối 32 KiB bằng tham số chia 32, nên `/S 128` đọc 131072 byte **[V]**. "Save OK!" được in mà không xét kết quả ghi file **[V]**.
  - `FE`/`FC` được gửi trước lệnh gọi `0x5AFE → 0x9F4C` ở cuối chương trình **[V]**. `0x9F4C` có vẻ là bước đóng file, nên thiếu `/j` thì EC reset trước và file có thể bị cụt **[I]**.
  - `/k` bỏ lệnh `AE` gửi tới port `64h` **[V]**.
  - Tham số đầu là tên file thay vì `/S` thì chương trình đi vào nhánh **flash**. Không để ảnh EC trên USB dùng để dump.
  - Trên AS01 thật, `/S 128 /j /k` đọc đủ 131072 byte, file không bị cụt **[V, dump]**. Lần đọc thứ hai chạy được ngay trong cùng phiên, nên sau `FC` EC đã nhận lại lệnh `DC` **[I]**. Quạt, sạc và bàn phím sau khi dump: **[U]**, chưa kiểm riêng.

### Dump từ máy thật

Chỉ chạy khi người dùng yêu cầu. `dump_bios_windows.bat` đã chạy đúng trên một máy 32G **[V, dump]**. `dump_ec.nsh` cũng đã đọc đúng EC, hai lần giống hệt nhau **[V, dump]**. Script Linux chưa chạy trên phần cứng thật. Lưu dump ngoài repo.

| Script | Chạy ở đâu | Tác dụng |
|---|---|---|
| [dump_bios_windows.bat](tools/dump_bios_windows.bat) | Slide, Windows, quyền admin | AFU `/O`, đọc BIOS hai lần. Cần `AFUWINx64.exe` và `amigendrv64.sys` cùng thư mục, hoặc bố cục repo |
| [dump_bios_linux.sh](tools/dump_bios_linux.sh) `spi [chip]` | PC khác có CH341A | đọc chip SPI hai lần, hai lần phải trùng |
| `dump_bios_linux.sh info` | Slide, Linux | DMI, ACPI, biến UEFI, 256 byte EC RAM. Không dump BIOS |
| `dump_bios_linux.sh compare A B` | máy bất kỳ | so hai dump BIOS. Vẫn trả mã 0 khi có dòng `OUTSIDE NVRAM` |
| [dump_ec.nsh](tools/dump_ec.nsh) | Slide, UEFI Shell | `mm 66 DD` hai lần như script hãng, rồi `ifu /S 128 /j /k`. Đọc hai lần trong một lần chạy: `ec1.bin`, chờ một phím, rồi `ec2.bin` |
| [collect_windows.bat](tools/collect_windows.bat) | Slide, Windows, quyền admin | chỉ đọc: thông tin sleep, driver, bảng ACPI đang chạy, minidump. Bản đầu đã chạy đúng trên máy thật. Bản có ghi ngắt lúc ngủ (`interrupts.etl`) và `powercfg /energy` cũng đã chạy đúng |
| [deep_sleep_test.bat](tools/deep_sleep_test.bat) | Slide, Windows, quyền admin | tắt tạm bộ điều khiển `AZAL`, chờ một lần ngủ 3 phút, in số giây ngủ sâu rồi bật lại. Khởi động lại sau khi thử để có lại âm thanh Realtek. Đã chạy đúng trên máy thật |
| [freeze_apps.bat](tools/freeze_apps.bat) | Slide, Windows, quyền admin | lần đầu bật lại driver `dam`, khởi động lại, lần sau đo một giấc ngủ: ứng dụng bị đóng băng bao lâu, công suất. Hoàn tác: `sc config dam start= disabled`. Đã chạy đúng trên máy thật |
| [hibernate.bat](tools/hibernate.bat) | Slide, Windows, quyền admin | bật Hibernate, tắt Fast Startup, rồi ngủ đông một lần để thử. Hoàn tác: `powercfg /h off`. Chưa chạy trên máy thật |
| [install_windows.bat](tools/acpifix/install_windows.bat) | Slide, Windows, quyền admin, chạy từ thư mục `out/usb` | ký và cài loader vào ổ trong (mục 4.9). Gõ `remove` để gỡ. Chỉ mới chạy với lệnh Windows giả lập |
| [install_linux.sh](tools/acpifix/install_linux.sh) | Slide, Linux, `sudo`, chạy từ thư mục `out/usb` | như trên. `remove` để gỡ. Đã chạy đúng trên Alpine trong QEMU, chưa chạy trên máy thật |
| [linux_sleep.sh](tools/linux_sleep.sh) | Slide, Linux, `sudo bash`, có sẵn trong `out/usb` | tìm chỗ treo khi ngủ. Mỗi lần gọi tự chạy phép thử tiếp theo; treo thì mở lại Linux và gọi lại đúng lệnh đó. Thứ tự: 1 chỉ driver, 2 thêm firmware và EC, 3 ngủ thật rồi thức bằng đồng hồ, 4 ngủ thật rồi thức bằng nút nguồn. Bước đầu tiên bị treo được thử lại với cổng PCIe không ngủ (`ports`), nếu vẫn treo thì không vào S0i3 (`shallow`); mỗi loại 3 lần, rồi 1 lần thức bằng nút nguồn. Mỗi lần gọi và sau mỗi lần thức, script ghi 10 byte EC RAM từ `0xB0` bằng `ec_sys` (chỉ đọc). Có `START` mà không có `BACK` là treo. `log` chỉ gom log. Các bước 1 đến 4 đã chạy trên máy thật; `ports`, `shallow` mới chạy với `/sys` giả lập |
| [build_ec_sleepfan.py](tools/build_ec_sleepfan.py) | máy bất kỳ | dựng ảnh EC tắt quạt khi ngủ (mục 5.10). Không flash gì |
| [dump_ec_startup.nsh](tools/dump_ec_startup.nsh) | USB dump EC | tự gọi `dump_ec.nsh` khi boot. Copy thành `EFI/BOOT/Startup.nsh` |
| [afu_verify.bat](tools/afu_verify.bat) | Slide, Windows, quyền admin | `AFUWINx64 bios-mod.rom /D`: AFU kiểm file, **không ghi**. Bản cũ (cùng lệnh `/D`) đã chạy trên máy thật 25/12/2026, ảnh mod đạt mọi mục |
| [afu_flash.bat](tools/afu_flash.bat) | Slide, Windows, quyền admin | kiểm SHA-256, `/D`, gõ `FLASH`, **ghi BIOS bằng `/p`**, rồi đọc lại chip để so. **Khóa luôn** (`WANT=NONE`): BIOS từ chối ảnh mod (mục 4.3). Bản này chưa chạy máy thật |

- `/O` có mô tả "Save current ROM image to file" trong chuỗi của AFU **[V]**. Trên máy thật nó đọc đủ 32 MiB, hai lần giống hệt nhau **[V, dump]**.
- Hai lần đọc AFU chỉ nên lệch trong `[0xC1000, 0x121000)` và `[0x19B0000, 0x1A00000)` **[I]**. Hai lần đọc bằng programmer khi máy tắt phải giống hệt.
- **So dump với ROM hãng đúng bản RAM.** Ngoài hai vùng trên, `compare` còn báo `OUTSIDE NVRAM` ở APCB `0x525000` và vùng APOB `[0x537000, 0x577000)`. Cả hai do máy tự ghi (mục 4.2) **[V, dump]**. Khác biệt ở chỗ khác cần được giải thích.
- Không dùng `flashrom -p internal`: hỗ trợ Phoenix chưa xác minh, và nó có thể dò cổng EC.
- **USB dump EC** (FAT32) chỉ chứa `EFI/BOOT/BootX64.efi`, `ifu.efi`, `dump_ec.nsh`, và `EFI/BOOT/Startup.nsh` chép từ `tools/dump_ec_startup.nsh` nếu muốn tự chạy. Không copy `Startup.nsh` của hãng, `FEC64.NSH` hay file `.bin`. Bản tự chạy bắt đầu đọc sau đếm ngược của shell, bấm ESC để bỏ qua. Không có `Startup.nsh` thì gõ `fs0:` (hoặc đúng ổ USB), rồi `dump_ec`. `BootX64.efi` và `ifu.efi` không có chữ ký số **[V]**, nên Secure Boot đang bật nhiều khả năng sẽ chặn USB này **[I]**. Lưu BitLocker recovery key trước khi đổi Secure Boot. Dùng bảng phân vùng **MBR với một phân vùng FAT32**: USB dạng này đã boot và dump được. USB GPT do macOS format (phân vùng EFI rỗng đứng trước) không hiện trong menu boot; nguyên nhân **[U]**, có thể do GPT hoặc do Secure Boot. Trên macOS: `diskutil eraseDisk FAT32 ECDUMP MBR diskN`, lệnh này xóa cả ổ.
- Dump BIOS trước khi dump EC. Trong lúc đọc, EC tắt ngắt và dừng vòng lặp chính (`0x0661`, `0x801B`) **[V]**, nên điều khiển quạt và sạc không được cập nhật. Các vòng chờ của `ifu` không có timeout **[V]**. Nếu treo, giữ nút nguồn; nội dung flash nhiều khả năng còn nguyên **[I]**. Gặp "EC ACK Fail" thì bỏ kết quả và không thử lại.
- Dump EC đạt khi: đúng 131072 byte, hai lần đọc trùng SHA-256, và với EC `00 1B 01` thì lệnh sau không in gì. Lệnh bỏ qua `0x4D` và `0x1B000–0x1FFFF` (mục 5.8). In nhiều dòng nghĩa là khác phiên bản hoặc đọc sai vùng. Kết quả trên máy thật ở mục 5.9.

```sh
cmp -l ec/ITE_Eii_00_AS01_A_V02001B.T6.bin ec1.bin |
  awk '{o=$1-1; if (o!=77 && o<110592) printf "DIFF %05X\n", o}'
```

---

## 4. BIOS

### 4.1 Bản đồ flash (bản 16G, offset trong file)

| Offset | Nội dung |
|---|---|
| 0x0001000–0x0063900 | nhiều blob firmware TI USB-C PD |
| 0x0020000 | EFS (bảng con trỏ firmware của AMD) |
| 0x0073000 | retimer Parade PS8830 |
| 0x0081000 | image EC Microchip (không phải EC của máy, **[I]**) |
| 0x00C1000 (0x20000) / 0x00E1000 (0x40000) | NVRAM của fTPM / dữ liệu NV của PSP (RPMC NVRAM). Riêng từng máy |
| 0x0121000 / 0x0122000 | PSP L1 và bản dự phòng |
| 0x0123000–0x0124800 | các bảng ISH (chọn slot A/B) |
| **0x0125000 / 0x0524000** | **slot A**: PSP L2 / BIOS L2 |
| **0x05B4000 / 0x09B3000** | **slot B**: PSP L2 / BIOS L2 |
| 0x1000000 (dài 0x9B0000) | FV chính. FV con chứa logo bắt đầu tại 0x1000090. DXE FV nén LZMA trong file `9E21FD93` ở 0x10D25C0 |
| **0x19B0000** (0x10000) | ROM hãng: toàn FFh. Máy thật: **khóa Windows OEM** (OA3/MSDM), khóa ở `0x19B0014`, 29 ký tự **[V, dump]**. Không phải vùng trống |
| 0x19C0000 (0x20000) | kho NVAR thứ nhất. ROM hãng chỉ có StdDefaults ở đây |
| 0x19E0000 (0x20000) | kho NVAR thứ hai. ROM hãng: toàn FFh (mục 4.7) |
| **0x1A00000 / 0x1D00000** | PEI/recovery FV, hai bản giống hệt, mỗi bản 0x300000 |

Bảng vùng flash trong `SmiFlash` (PE32 giống nhau ở ba ROM, bảng tại file offset `0x5B0A`, mỗi mục `0x4A` byte) **[V]**. Ý nghĩa cờ **[I]**:

| Cờ | Vùng |
|---|---|
| 0 (ghi thường) | ROM SIG `0x20000`, PSP L1 `0x121000`, ISH A `0x123000`, PSP L2A `0x125000`+0x3FF000, BIOS L2A `0x524000`+0x90000 |
| 1 (có vẻ được giữ lại) | fTPM NVRAM `0xC1000`+0x20000, PSP NV DATA `0xE1000`+0x40000 |
| 2 (dự phòng) | BACKUP REGION `0x5B4000`+0x48F000, PSP L1 backup `0x122000`, ISH B `0x124000` |

### 4.2 Các bản sao phải sửa đồng thời

Bảng này đúng cho ba ROM hãng **[V]**. Trên máy thật xem phần dưới.

| Dữ liệu | Offset | Ghi chú |
|---|---|---|
| APCB cấu hình (0x128 B) | 0x525000, 0x534000, 0x9B4000, 0x9C3000 | 4 bản giống hệt |
| APCB lớn, có dữ liệu SPD (0x169C B) | 0x528000, 0x9B7000 | 2 bản giống hệt |
| PEI FV | 0x1A00000, 0x1D00000 | 2 bản giống hệt |
| Slot A / slot B (PSP L2 + BIOS L2, gồm cả APCB ở trên) | `[0x125000, 0x5B4000)` / `[0x5B4000, 0xA43000)` | giống hệt từng byte ở cả ba ROM |

Với **ROM hãng**, sửa byte tại X trong slot A thì sửa cả X + 0x48F000. BIOS directory của cả hai slot cùng trỏ tới hai bản PEI FV ở trên. **FV chính (DXE, Setup, logo) chỉ có một bản**: slot A/B không cứu được lỗi ở vùng này **[I]**.

**Dump máy thật [V, dump].** Slot A và B không còn giống nhau. Máy chỉ ghi slot A, nên slot A có vẻ đang được dùng **[I]**:

- APCB nhỏ đầu tiên (`0x525000`) được ghi lại, dài `0x348` thay vì `0x128`, checksum đúng. Có thêm nhóm `GNBG` trước `TOKN`, nên token UMA dời từ `+0x118` sang `+0x338`. Ba bản nhỏ còn lại và hai APCB lớn vẫn như file hãng.
- `[0x537000, 0x577000)` (BIOS directory type `63h`) chứa khối `APOB` do máy ghi, có vẻ là dữ liệu khởi tạo RAM **[I]**. File hãng để FFh.
- FV chính, hai bản PEI, EFS và các bảng ISH giống file hãng.

**Vì vậy với dump:** đọc từng APCB, tìm token theo cấu trúc, sửa rồi tính lại checksum của riêng bản đó. Không dùng offset cố định, không chép theo X + 0x48F000.

Cấu trúc APCB: header `0x80` byte, độ dài ở `+0x08`. Mỗi nhóm có header gồm chữ ký 4 byte, u16 id, u16 độ dài header, u16 version, u16, u32 kích thước. Bên trong là các type có header 16 byte. Nhóm `TOKN` (id `0x3000`) gồm các cặp token/giá trị u32; type 0/1/2/4 có vẻ là bool/u8/u16/u32 **[I]**.

APCB lớn cũng có token `0x37B1F8CF` (0x529654, 0x9B8654) với giá trị 0x20 ở cả ba ROM. Đây **không phải** bản sao bị sót của giá trị UMA; đừng sửa theo.

Checksum APCB: byte tại `+0x10`, chọn sao cho tổng mọi byte trong độ dài ghi tại `+0x08` bằng 0 mod 256. Đã kiểm tra đúng trên cả 6 APCB của cả 3 ROM.

### 4.3 Chữ ký và bảo vệ

- **Aptio capsule** (RSA2048/SHA256) ở 0x125244C (16G), 0x1252414 (32G), 0x125242C (64G). UEFIExtract 0.40.0 báo cả `Signature: valid` và `Root signature: valid` trên ba ROM **[V]**. Vùng ký phủ gần hết ROM. **Sửa trong vùng ký làm hỏng chữ ký, và không có khóa riêng để ký lại.**
- Ví dụ ngoài các `Signed range` của capsule **[V]** gồm FV logo `[0x1000090, 0x1020090)`, EFS `[0x20000, 0x21000)`, vùng khóa Windows `[0x19B0000, 0x19C0000)` (**không được ghi đè**) và vùng FFh `[0xA43000, 0x1000000)`. Kiểm tra log đúng ROM trước mọi thay đổi. Phạm vi này không chứng minh vùng trống dùng được hoặc AFU chấp nhận.
- **Chữ ký capsule trên dump:** UEFIExtract báo `Signature: invalid`, `Root signature: valid`, vì vùng ký gồm cả NVRAM, APCB và APOB mà máy tự ghi **[V, dump]**. Máy đó vẫn khởi động, nên chữ ký này có vẻ không được kiểm lúc boot **[I]**. Điều này không nói gì về PSB, mã đã sửa, hay việc AFU có nhận ảnh đó không.
- **Logo [V]** nằm trong FFS `7BB28B99-61BB-11D5-9A5D-0090273FC14D` tại `0x1000108`, dài `0x45F`. Section GUID-defined tại `0x1000120`, dữ liệu LZMA `[0x1000138, 0x1000567)`. Sau giải nén, bỏ header raw 4 byte mới tới BMP 1920×1080, 4 bpp. Ghi BMP trực tiếp vào đầu FV sẽ phá header. Cảnh báo `IMG-012` tại `0x1000090` đã có trên cả ba bản gốc.
- BIOS từ chối ROM mod khi ghi bằng AFU (xem dưới). Muốn nạp ROM mod phải dùng programmer ngoài.
- **Secure Flash đang bật [V, ảnh chụp máy thật].** AFU 5.15.02 in `System Secure Flash ... Enabled`. AFU có chuỗi `Secure Flash Rom Verify fail`, `Enable Secure Main BIOS Flashing`; `SmiFlash`, `FlashDriverSmm`, `PrepareWhiteListSmm` có chuỗi `AMD rom armor` **[V]**. **Ghi thật bị từ chối [V, ảnh chụp máy thật, 25/12/2026]:** người dùng chạy bản `afu_flash.bat` cũ (`/p /b /k /l /x`) với ảnh `e5dada4d…`, AFU dừng sau `Loading File To Verify Memory ... Done` với `18 - Error: Secure Flash Rom Verify fail.`, exit code 24. Không có dòng xóa hay ghi nào trên màn hình, nên có vẻ chip chưa bị đổi **[I]**; chưa đọc lại chip để xác nhận. Không có khóa để ký lại, nên **AFU không nạp được ảnh mod nào**. Không thử lại bằng cờ khác.
- **`/D` đạt không có nghĩa là ghi được.** Ngày 25/12/2026 `/D` chạy trên máy thật với ảnh `e5dada4d…`: FFS Checksums, RomLayout, Capsule Header, File Size, ROM ID và Verification Status đều `Pass`, exit code 0 **[V, ảnh chụp máy thật]**. UEFIExtract báo cùng ảnh đó `Signature: invalid` **[V]**, nên `/D` có vẻ không kiểm chữ ký **[I]**. Nó chỉ cho biết file đúng cấu trúc và đúng máy.
- **[afu_flash.bat](tools/afu_flash.bat)** nhận ảnh theo SHA-256, không theo tên. Chỉ điền `WANT` và `ORIG` khi dump mới đạt đủ: hai lần đọc khớp ngoài NVRAM, FV chính đúng `FV_SHA256`, `AMD_PBS_SETUP[0x38]` khác 0 ở mục cuối chuỗi NVAR, ảnh mod chỉ khác dump trong khối LZMA. Chỉ dùng `/p`, có vẻ đủ cho FV chính **[I]**; bỏ `/b /k /l /x /n`. Sau khi ghi, script đọc lại chip và báo `WRITTEN`, `NOT WRITTEN` hoặc `UNKNOWN`. Trước khi flash, USB phải có loader từ bản `6718d456…` (mục 4.9).
- **Secure Boot của máy đã dump [V, dump, 23/12/2026].** PK, KEK và một khóa trong `db` là khóa tự tạo ngày 13/11/2026, có vẻ do `sbctl` **[I]**. Chứng chỉ "Database Key" có SHA-256 `0380CB5C8EE83B661FDF8625C7E9B55E7DE4144303C7D5F6CF9322477A68DC9F`. `db` còn có các CA của Microsoft (2011 và 2023). Khóa riêng còn trên máy không: **[U]**. **Đừng chọn `Restore Factory Keys` hay `Reset To Setup Mode`**: mất khóa tự tạo. Setup có mục `Append` cho `db` từ file **[V]**.
- **PSB (Platform Secure Boot): bằng chứng trái chiều, trạng thái fuse trên CPU [U].**
  - Nghiêng về có dùng: BIOS directory có khóa công khai RTM type 05h (0x524400, 0x9B3400), và khóa này ghi mục đích sử dụng `8h (platform secure boot)` **[V]**.
  - Nghiêng về không dùng: không có mục chữ ký RTM type 07h **[V]**.
  - Tác động phụ thuộc vùng được xác thực và cấu hình máy **[U]**. Không suy ra máy có khởi động được từ riêng chữ ký capsule. **Phải kiểm tra trên máy thật trước khi mod.**
- `AmdSpiRomProtectDxe` đăng ký hàm `0x82C` chạy ở **ReadyToBoot** **[V]**. Hàm đọc 16 byte từ `0xFEC10000`; nếu có byte khác FFh, nó ghi `06h` vào `0xFEC10009` và xóa bit 22–23 của `[0xFEC10000]` **[V]**. Có vẻ để chặn lệnh ghi SPI `06h` và khóa thanh ghi **[I]**. Module không đặt dải địa chỉ nào. `AmdSpiRomProtectPei` chỉ gọi một dịch vụ PEI rồi thoát, không khóa gì **[V]**.
- `SmiFlash`, `FlashDriverSmm` và `PrepareWhiteListSmm` có chuỗi "AMD rom armor" **[V]**. ROM Armor có đang bật không: **[U]**. Nếu bật, ghi SPI từ hệ điều hành có thể bị chặn **[I]**.
- Điện áp, model và vị trí chip SPI: **[U]**. `FlashDriver` hỗ trợ chip của nhiều hãng nên không giúp đoán được. Đọc mã trên chip trước khi kẹp programmer; nhầm 3.3 V với 1.8 V có thể làm hỏng chip.

### 4.4 Khác biệt giữa ba bản RAM **[V]**

- **32G và 64G** có vùng `[0x19C0000, 0x19E0000)` giống hệt. APCB lớn khác 8 byte ở `+0x0C`, `+0x0D`, `+0x10` và 5 vị trí dưới đây. APCB nhỏ chỉ khác 3 byte `+0x0C`, `+0x0D`, `+0x10`. Khoảng 20 module (Setup, AMITSE, Nvram…) lệch vài byte, một phần là ngày giờ build; vì DXE FV nén LZMA nên diff thô rất lớn. Hãy so từng module sau giải nén.
- **16G và 32G** khác thêm:

| Mục | 16G | 32G / 64G |
|---|---|---|
| UMA (VRAM iGPU), APCB token `0x37B1F8CF` | 0xC00 = 3 GB | 0x1800 = 6 GB |
| Default `NB Azalia` (`AmdSetupPHX`+0x184) | 0 (Disabled) | 0x0F (Auto) |
| APCB lớn, 20 byte tại +0x971 | `MT62F1G32D2DS-026 WT` | toàn 0 |
| APCB lớn, 3 byte tại +0x986 | `80 2C 42` | `00 00 00` |
| AMITSESetupData sau giải nén | 161880 byte | 161888 byte, 32G và 64G giống nhau |

**Không nhận dạng bản RAM bằng chuỗi SPD hay giá trị UMA.** Cả ba đều có `MT62F1G32D2DS-026 WT` tại APCB lớn +0x581. Bản 16G có thêm chuỗi đó tại +0x971. Bản 32G và 64G cùng UMA nhưng khác dữ liệu bộ nhớ. So SHA-256 toàn ROM với đúng bản RAM.

| Offset tương đối trong mỗi APCB lớn | +0x895 | +0x896 | +0x89C | +0x8A0 | +0x8A8 |
|---|---|---|---|---|---|
| 16G | 21 | 95 | 02 | 00 | AA |
| 32G | 21 | B5 | 0A | 48 | AA |
| 64G | 29 | F5 | 49 | 51 | B4 |

Byte hex dùng để đối chiếu. Ý nghĩa từng trường **[U]**. Không chuyển bản RAM bằng cách chép các byte này.

Default UMA không chỉ nằm trong APCB: `CbsBasePeiPHX`, `CbsBaseDxePHX`, `CbsSetupDxePHX`, `CbsSetupSmmPhx` và biến `AmdSetupPHX` trong StdDefaults (0x19C0000) cũng đổi theo. Chỉ sửa APCB thì default của Setup sẽ lệch với APCB.

Trong ROM hãng, token nằm ở APCB+0x118, giá trị u32 ở APCB+0x11C. Token `0xB331378E` ở APCB+0x120 cũng khác nhau, ý nghĩa **[U]**.

### 4.5 Module quan trọng

| Module | GUID | Vai trò |
|---|---|---|
| Setup | `899407D7-99FE-43D8-9A21-79EC328CAC21` | menu BIOS |
| AMITSE | `B1DA0ADF-4F77-4070-A88E-BFFE1C60529A` | giao diện Setup, quyết định menu nào hiện |
| AMITSESetupData | `FE612B72-203C-47B1-8560-A66D946EB371` | Freeform nén LZMA **[V]**, cách chọn menu **[U]** |
| CbsSetupDxePHX | `95BA4462-7EF0-49A3-9702-6896C39E414C` | AMD CBS |
| AmdPbsSetupDxe | `BBB77CB9-762D-436C-AC40-8EE4901C3446` | AMD PBS |
| AodDxe | `442BA91E-B0A8-499F-94F7-2E922C9AAE0D` | ép xung |
| OEMGfxUMASizeDxe | `EE970ADE-A2CF-4FDC-B3CE-8C0C9C69F731` | đổi UMA theo EC (mục 4.6) |
| BatteryInfoDxe | `23F0F40F-686D-45E4-B26E-11F9F265CF66` | thông tin pin, truy cập EC qua 62/66 |
| OEMECPei | `B1BE2060-4EF0-49ED-AD8A-2F7230573034` | **stub rỗng**: entry point chỉ `xor eax,eax; ret` **[V]** |
| ScreenRotation | `CCF9768E-73A0-45A9-BA1D-0C56818E3A3A` | xoay màn hình của Setup (biến `ScreenRotationPolicy`, mục 4.9) |
| SmiFlash / SecSMIFlash | `BC327DBD-…` / `3370A4BD-…` | flash qua SMI |
| OA3 / OA3_SMM | `76D5CF91-0C55-434E-97C2-D2825C82E610` / `8434DA1F-5CEB-402E-A93C-038CBE0F3F0E` | tham chiếu `0xFF9B0000` và `MSDM` **[V]**, có vẻ tạo bảng MSDM từ khóa Windows ở `0x19B0000` **[I]** |
| DSDT | `C118F50D-391D-45F4-B3D3-11BC931AA56D` | ACPI chính, kèm hơn 50 SSDT |

### 4.6 `OEMGfxUMASizeDxe`: EC điều khiển kích thước VRAM **[V, đọc từ mã]**

PE32 của module giống nhau ở ba ROM (SHA-256 `f9022cd807742ff5811a21e5d41a7c7c74848291f588507f03241831d23c717a`). Các địa chỉ sau nằm trong PE32 đã trích. Khi DXE chạy, module thực hiện các bước sau.

1. Đọc EC RAM `0x9F` (byte thấp) và `0xA0` (byte cao) qua lệnh `80h`, ghép thành số MB.
2. Tại `0x582–0x59B`, ghép `(high << 8) + low`. Sau khi tìm được protocol, đọc token `0x37B1F8CF` tại `0x5CB`.
3. Nếu số từ EC khác 0 và khác token, yêu cầu ghi tại `0x5EE`. Nhánh thành công gọi tiếp protocol tại `0x604` (lưu APCB **[I]**), kể cả khi không đổi token. Nhánh đã yêu cầu ghi và không báo lỗi mới gọi reset tại `0x623`. Không thấy kiểm tra riêng kết quả đọc token trước khi so giá trị ở `0x5D5`.

**Rủi ro ghi dở.** Hai byte được đọc riêng. Nếu chỉ một byte được cập nhật trước boot, BIOS có thể dùng giá trị ghép sai. Không ghi thử. `0` bỏ qua yêu cầu đổi, không khôi phục giá trị cũ. IFR dùng u32, `Auto = 0xFFFFFFFF` không biểu diễn được trong cặp EC u16.

Mã EC không có tham chiếu DPTR trực tiếp nào tới `0x049F`/`0x04A0`, nên giá trị có vẻ do phần mềm trên host ghi vào (ví dụ AYASpace) **[I]**. Module không kiểm tra giá trị hợp lệ: ghi số lạ có thể khiến máy không khởi động được. Các giá trị có trong IFR (MB): 64, 80, 96, 128, 256, 384, 512, 768, 1024, 2048, 3072, 4096, 6144, 8192, 16384 **[V]**.

Reset EC xóa cặp byte này về 0 (mục 5.2) **[V]**. EC không bị reset khi chỉ khởi động lại host **[I]** (tính năng UMA cần giá trị sống qua lần khởi động lại; chưa thử trên máy), nên giá trị có thể còn hiệu lực ở lần boot sau.

**EC hỏng có thể làm BIOS treo.** Mọi vòng chờ port `66h` trong module (`0x4E4–0x580`) đều không có timeout **[V]**. EC mod không trả lời lệnh `80h` thì máy dừng ở đây. Module ghi `EBh` (chờ IBF) và `ECh` (chờ OBF) ra port `80h`, có thể dùng để chẩn đoán.

### 4.7 Biến Setup

`AmdSetupPHX`, GUID `3A997502-647A-4C82-998E-52EF9486A247`, dài 0x67F:

| Offset | Kiểu | Ý nghĩa |
|---|---|---|
| 0x17C | u8 | iGPU Configuration (0 tắt, 1 UMA_SPECIFIED, 2 UMA_AUTO, 3 GAME_OPTIMIZED, 15 Auto) |
| 0x17E | u32 | UMA Frame buffer Size, tính bằng MB |
| 0x184 | u8 | NB Azalia (audio) |
| 0x1B8 / 0x1B9 | u8 / u32 | SPL control / SPL (mW) |
| 0x1BD / 0x1BE / 0x1C2 / 0x1C6 | u8 / u32 / u32 / u32 | PPT control / fast PPT (mW) / slow PPT (mW) / slow PPT time (s) |
| 0x1CA / 0x1CE | u8 / u32 | STAPM control / Tskin time constant (s) |
| 0x1CB / 0x1CC / 0x1CD | u8 mỗi trường | System Temperature Tracking / STAPM Boost Override / STAPM Boost |
| 0x243 | u32 | APU-only sPPT (mW) |

Offset tính từ đầu payload, số nhiều byte theo little-endian. Trong ba ROM hãng, NVAR `AmdSetupPHX` của StdDefaults bắt đầu tại `0x19C07ED`, payload tại `0x19C0804`, UMA tại `0x19C0982`, Azalia tại `0x19C0988` **[V]**. Khi đọc biến đang dùng, xác minh lại GUID, kích thước và phần header của công cụ.

**Tìm biến trong dump.** Offset thay đổi sau mỗi lần ghi biến, nên phải đọc theo cấu trúc:

1. Đọc cả hai kho `0x19C0000` và `0x19E0000`. Kho đang dùng có vẻ là kho có `MonotonicCounter` lớn hơn **[I]**; kho kia giữ giá trị cũ. Trong dump đã xem, kho đang dùng là `0x19E0000`.
2. Mỗi mục: `NVAR`, u16 kích thước, u24 `next`, u8 thuộc tính (`80h` hợp lệ, `10h` có header mở rộng, `08h` chỉ có dữ liệu, `04h` GUID nằm trong mục, `02h` tên ASCII, `01h` runtime). Không có `04h` thì mục chỉ ghi chỉ số vào bảng GUID, bảng này lấp từ cuối kho xuống.
3. Khi cập nhật, BIOS thêm mục "chỉ có dữ liệu" và nối bằng `next`. Giá trị hiện tại là **mục cuối chuỗi**. Đọc mục đầu là đọc giá trị cũ.

Các biến khác: `AMD_PBS_SETUP` (`A339D746-F678-49B3-9FC7-54CE0F9DF226`, 0x500 B), `AodSetupPhx` (GUID `5ED15DC0-EDEF-4161-9151-6014C4CC630C`, 0x1A8 B).

Form Setup có đủ Main, Advanced, Chipset, Security, Boot, Save & Exit, cùng link tới AMD CBS và AMD PBS. Nhiều mục bị `SuppressIf` ẩn (Setup 160, CBS 213, AOD 100, PBS 44). Menu nào thực sự hiện trên máy vẫn **[U]**.

`AMITSESetupData` (`$SPF`, bản 32G) có bảng offset tại `0x28`, danh sách 147 trang tại `0x60`, vùng control tại `0x33E0`. Trường nghi là cờ và điều kiện đều bằng 0 ở mọi trang và mọi control **[V]**, nên không thấy cờ ẩn tĩnh nào ở đây. Trong form Advanced, link AMD CBS và AMD PBS không có `SuppressIf` **[V]**.

### 4.8 ACPI và EC

- EC: `\_SB.PCI0.SBRG.EC0`, port 62h/66h, region `ECF2` dài `0xFF` byte (offset `0x00–0xFE`). DSDT.aml giống nhau ở cả ba ROM **[V]**.
- `_Q0A` đổi nguồn AC, `_Q0B` pin, `_Q0C`/`_Q0D` nắp máy.
- **Xung đột tên trường [V]**. `EC0._Q0A` ghi `SHIP = Zero` khi có AC. `SHIP` ở offset `0x07` cũng là nơi EC khởi tạo tháng build. Giá trị đọc lúc chạy có thể khác tháng. Đừng suy chức năng EC chỉ từ tên trong DSDT.
- `BAT0._BIF` trả chuỗi giả: "Li-ion Real Battery", serial "123456789", "Amd Battery".
- DSDT và các SSDT giống nhau ở ba ROM **[V]**. Khi boot, firmware đổi một số tên, ví dụ `M042` thành `Z009`. SSDT tách từ ROM gọi `EC0.M042` không có trong DSDT, nhưng đó không phải lỗi. **Không nạp DSDT tách từ ROM vào Windows**: địa chỉ GNVS trong đó là giá trị mẫu. Chỉ vá bảng đang chạy.

### 4.9 Lỗi ACPI đã biết và bản vá

Byte vá nằm ở [patch_acpi.py](tools/patch_acpi.py), nguồn duy nhất cho cả loader và bộ dựng ROM. Offset tính trong từng bảng của ROM. Nhóm `ac` đã chạy đúng trên một máy 32G thật, nạp bằng loader USB (người dùng xác nhận 23/12/2026). Nhóm `touch`: cùng máy đó, bật lại Goodix, 10 lần khởi động không bị 0x133, cảm ứng chạy; **ngày 25/12/2026 người dùng báo 0x133 quay lại dù boot bằng loader mới từ USB, lúc bật máy, sau khi tắt hẳn**, nên riêng bản vá DSDT chưa đủ. Loader giờ tắt thêm ngắt chân 32 trước khi mở hệ điều hành; đã chạy trên máy thật một lần, đang chờ thử nhiều lần. Nhóm `button`: cùng máy đó, sleepstudy ngày 24/12/2026 ghi phiên ngủ kết thúc bằng "Power Button" sau một lần bấm; chưa thử lặp lại nhiều lần.

| Nhóm | Lỗi | Bản vá |
|---|---|---|
| `ac` | `\_SB.ACAD._PSR` rỗng nhưng thiết bị vẫn bật; `EC0.ADP1` có `_PSR` đúng thì `_STA` trả 0 **[V]**. Windows mất % pin khi cắm sạc, phải disable Microsoft AC Adapter | DSDT `0x7DFF`: `0F`→`00`. `0x82C6`: `_STA`→`XSTA`. Bốn `Notify` tại `0x7FF5`, `0x800A`, `0x84EE`, `0x8537`: `ACAD`→`ADP1`. Giữ tên `ACAD` vì `_WAK` ghi `ACAD.ACDC` |
| `touch` | `I2CA.TCS1.INTI` ghi `0x10041A00` vào thanh ghi GPIO `0x20`, tự bật hai bit ngắt `0x1800` của driver GPIO **[V]** | DSDT `[0x75F9, 0x76FF)`: `INTI`/`INTO` giữ nguyên hai bit đó. Lấy chỗ từ `ASEL`, method không có nơi gọi |
| `button` | `GPIO._EVT(0)` chỉ báo `PWRB` khi EC RAM `0xCC` bit 0 bằng 1, nhưng không thấy mã EC nào tham chiếu `0x04CC` **[V]** | SSDT `CPMGPIO0` `0x86D`: `7B`→`7D`. Chỉ vá khi FADT flags có cả bit 4 và bit 21, để tránh bấm đúp ở chế độ S3 |
| `heartbeat` | `PMF.PMF1` báo chu kỳ heartbeat 60 giây, nhưng `APMF` hàm 4 không trả giá trị. Linux gọi nó mãi nếu thiếu `acpi=strict` (xem dưới) | SSDT `CPMPMF` `0x85D`, 9 byte: `M492 = M493` thành `M492 = Zero` và ba `Noop` |

**Màn hình xanh 0x133 lúc khởi động [V, dump trên một máy].** Năm minidump (15/12 hai lần, 23/12, 24/12 19:20, 25/12 15:27) cùng tham số 1 = 1, chết 124–126 giây sau khi bật, cùng bản `amdgpio2.sys` `2.2.0.137` và `msgpioclx.sys`. Disable thiết bị `GDIX1002` thì hết lỗi.

Chuỗi sự kiện:

1. Chân 32 đã có đủ hai bit bật ngắt `0x1800` trong phần cứng, trong khi Windows chưa bật nó. Dump 25/12: danh sách chân đang bắn = `0x100000000` (bit 32), danh sách Windows đã bật = `0x6C4000000106080D`, trùng đúng 12 chân của `_AEI`, không có 32 **[V, dump]**.
2. `AMDGpioQueryActiveInterrupts` (`0x2A41`) `AND` hai danh sách, ra 0, nên không ai xóa ngắt **[V]**. Nó bắn mãi, tới khi Windows bật chân 32.
3. `GoodixTouchDriver` khởi động, `msgpioclx` sắp gửi yêu cầu bật chân. Hàm gửi (`0x2DFE0`) nằm trong mã phân trang và vắt qua ranh giới trang `0x2E000`. Cả năm dump đều dừng ở lỗi đọc trang này: mã lỗi `10h`, địa chỉ `msgpioclx+0x2E000` **[V, dump]**.
4. Đọc trang cần ổ đĩa, nhưng CPU bận xử lý ngắt, nên không bao giờ xong và Windows dừng sau 120 giây **[I]**. Trang đã có sẵn trong RAM thì chân được bật ngay và máy chạy bình thường **[I]**. Vì vậy lỗi lúc có lúc không, và vài lần khởi động tốt không chứng minh được gì.

- **Bản vá `touch`** chỉ ngăn `INTI` tự bật `0x1800`; `INTI`/`INTO` đã vá **giữ** hai bit đang có. `amdgpio2` và `msgpioclx` không xóa chân lạ lúc khởi động **[V]**.
- **Chân 32 đã bật trước khi Windows chạy [V, ảnh chụp máy thật, 25/12/2026].** Loader đọc `0xFED81580` = `18043B00` ngay trước khi mở Windows, và nhóm `touch` đã vá xong ở lần đó. Giá trị này là ngắt theo mức, tích cực thấp, đang báo ngắt, có cả bit 11, 12, 13. Không phải do `INTI` ghi (`10041A00`), cũng không phải do `amdgpio2`, vì driver này đặt thêm bit 5 cho chân tích cực thấp **[V]**.
- **Ai ghi giá trị đó: [U].** Không phải bảng chân của BIOS: `$A10` trong `AmdCpmOemInitPeim` đặt chân 32 = `0x882`, hàm đặt chân (`0x5142` của `AmdCpmInitPeim`) chỉ ghi byte 2 và mux; không module nào có địa chỉ cố định `0xFED81580` **[V, đọc mã]**. Còn lại là giá trị mặc định của chip, firmware PSP, hoặc mã tính địa chỉ lúc chạy. Có vẻ lần khởi động nào cũng vậy **[I]**, mới đo một lần.
- **Cách sửa trong loader (`touch_pin_off`).** Ngay trước khi mở hệ điều hành, nếu bit 12 đang bật thì ghi lại giá trị vừa đọc `& 0xFFFFE7FF`, đúng phép mà `amdgpio2` dùng để tắt chân (`0x17B7`) **[V]**. Trên máy thật, đọc lại được `18042B00`: bit 12 tắt, bit 11 vẫn còn **[V, ảnh chụp máy thật]**. Như vậy là đủ: hàm che ngắt của `amdgpio2` (`0x24FA`) cũng xóa bit 12 và **đặt** bit 11 **[V]**. Bản loader đầu tiên báo nhầm `still on` vì xét cả bit 11. Chỉ chân 32, chỉ khi nhận ra EC của AS01, và cần nhóm `touch` đã vá, nếu không `INTI` lại bật chân. Chưa có đủ số lần khởi động để kết luận hết 0x133.
- Boot thẳng bằng F7 không có cách sửa này. ROM mod cũng không.
- Khi gặp 0x133 nữa, xem trước hết stack có đi qua `msgpioclx` và `amdgpio2` không: 0x133 là mã chung, driver khác cũng gây được.

**Sleep.** `AMD_PBS_SETUP[0x38] = 0` chọn S3, nhưng không bảng nào có `_S3` **[V]**. Phải bật Modern Standby trong Setup. Khi đã bật, máy ngủ nhưng quạt vẫn quay: sleepstudy cho thấy mỗi lần nghỉ sâu không quá 16 ms, APU ăn khoảng 2,9 W **[V, dump]**. EC chỉ tắt quạt khi `0x00B0` ≠ 1 (mục 5.5). Thứ đánh thức CPU: **[U]**.

- Lần đo thứ hai (23/12/2026, 917 s, dùng pin, danh sách tiến trình lúc thu thập không có AYASpace): nghỉ sâu 77 %, mỗi lần vẫn chỉ khoảng 4–8 ms, APU 1,9 W. "System Interrupts" là một trong hai mục tốn CPU nhất. `HwDripsResidencyInUs` = 2^64−1, tức Windows không có số đo ngủ sâu của phần cứng **[V, dump]**.
- `ACPI\AMDI0009` (PEP) đang chạy driver chung `machine.inf`, và máy không cài gói `amdmicropep.inf` của AMD **[V, dump]**. Người dùng đã cài MicroPEP (gói chipset 8.11.26.148) nhưng quạt vẫn quay.
- **Sau khi cài MicroPEP (24/12/2026) [V, dump].** `AMDI0009` chạy `oem90.inf`. `HwDripsResidencyInUs` giờ là số hợp lệ và bằng 0, `DripsTransitions` = 0. Phiên ngủ 619 s nêu hai thiết bị bận 97 %: `XHC0`, do `Xbox 360 Controller for Windows` ở `PRT3` (tay cầm gắn sẵn), và `AZAL` (âm thanh Realtek). Cả hai đều có trong danh sách ràng buộc của `PEP`.
- File ghi ngắt lúc ngủ: một ngắt KMDF bắn đều khoảng 170 lần/giây, theo nhịp 4 ms **[V, dump]**. Có vẻ là tay cầm USB gửi báo cáo liên tục **[I]**. Phép thử tiếp theo: tắt cả tay cầm và Realtek Audio trong Device Manager rồi cho ngủ. SoC cần cả hai cùng nghỉ, nên tắt một thứ chưa đủ để kết luận **[I]**.
- **Đã tắt cả hai (24/12/2026) [V, dump].** Ngắt 170 lần/giây biến mất, nên tay cầm là nguồn của nó. Quạt vẫn quay, `HwDripsResidencyInUs` vẫn 0. Chưa kết luận được: trong lúc ngủ ổ NVMe có khoảng 20–1600 ngắt/giây, và `TiWorker.exe` (Windows Update) đã dùng 340 giây CPU, có vẻ là nguồn của việc đọc/ghi **[I]**.
- Sleepstudy của máy này chỉ có chi tiết thiết bị chặn ở các phiên dài hơn 10 phút (có ở 619, 758, 917 s; không có ở 580 s trở xuống) **[V, dump]**. Mỗi lần đo phải ngủ ít nhất 15 phút.
- **`AZAL` là thứ chặn chính còn lại [V, dump].** Khi tay cầm bị tắt, năm phiên ngủ 1635–7687 s ngày 24/12/2026 cho `XHC0` 0 %, `AZAL` 97–99 %, `HwDripsResidencyInUs` = 0, khoảng 2,5 W khi dùng pin. Tắt `Realtek(R) Audio` không làm `AZAL` nghỉ. Các đợt ngắt USB cách nhau 3,5 giây không giữ `XHC0` bận.
- **Lần đầu có ngủ sâu thật [V, dump].** Sau khi tắt bộ điều khiển `AZAL` và `XHC0` bằng `pnputil`, hai phiên 87 s và 1428 s có `HwDripsResidencyInUs` = 1,1 s và 33,6 s. Quạt vẫn quay, nhưng ngủ sâu chỉ chiếm 2,35 %, chia thành 352 lần, và máy ăn 7,7 W, nên chưa kết luận được về EC. Nhật ký cho thấy Windows quét lại USB trong phiên thứ hai; lý do **[U]**.
- Bật lại `AZAL` xong, codec Realtek hiện ra với `SUBSYS_10EC0269` thay vì `02F3F300` và nhận driver chung `hdaudio.inf` của Microsoft **[V, dump]**. Có vẻ codec mất cấu hình BIOS đã nạp, khởi động lại sẽ có lại **[I]**. Không đổi tay sang driver chung được: Windows cài lại Realtek ngay (người dùng báo).
- **Không chỉnh được thời gian nghỉ của Realtek qua registry [V, ảnh chụp máy thật].** Ghi `ConservationIdleTime`, `PerformanceIdleTime` = `0A000000` thành công, nhưng sau `pnputil /restart-device` cả hai về `00000000`. Phiên ngủ 300 s sau đó vẫn ngủ sâu 0. Driver hay dịch vụ Realtek ghi đè: **[U]**. Theo Microsoft, thiếu hai giá trị này hoặc bằng 0 là không tự nghỉ.
- **`AZAL` đúng là một thứ chặn, nhưng không phải duy nhất [V, ảnh chụp máy thật].** Tắt bộ điều khiển `AZAL`, tay cầm vẫn tắt: ngủ 207 s, CPU nghỉ 28 s chia 45 lần, ngủ sâu 4,4 s, 7,6 W, quạt vẫn quay. Ba phiên có ngủ sâu cho cùng một tỉ lệ, khoảng 0,1 giây ngủ sâu mỗi lần CPU nghỉ (33,6/352, 3,7/40, 4,4/45), nên có vẻ thứ gì đó đánh thức chip gần như ngay lập tức **[I]**. Nguồn đánh thức: **[U]**. Vì ngủ sâu quá ngắn, vẫn chưa biết EC có tắt quạt ở S0i3 không.
- **Hướng thay thế: Hibernate.** Firmware có `_S4` **[V]**, `powercfg /a` chỉ báo chưa bật **[V, dump]**. Mở máy từ Hibernate qua loader USB: chưa thử. Giữ Fast Startup tắt, vì nó khôi phục phiên kernel cũ và có thể bỏ qua bảng ACPI vừa vá **[I]**.
- **Realtek không được phép tự nghỉ [V, dump].** Phiên 1169 s chiều 24/12/2026: `AZAL` 98 %, ngủ sâu 0. Hai thời gian trong `PowerSettings` của Realtek (`6.0.9568.1`) bằng 0, `HDAudBus` có ngắt đều mỗi 0,5 giây. Driver chung của Microsoft đặt 30 giây khi dùng pin. Một phiên 207 s trong cùng lần boot với driver đó có 3,7 s ngủ sâu dù không tắt bộ điều khiển nào, nên nguyên nhân có vẻ là thời gian bằng 0 **[I]**.
- **EC không được ACPI báo khi ngủ [V].** `UPEP` gọi `EC0.UPHK`, nhưng không bảng nào định nghĩa method này. EC rời `0x00B0 = 1` tại `0xC99A` khi thanh ghi `0x1604` bit 1 bằng 0 (và xét thêm `0x1609` bit 6), có vẻ là `SLP_S3#` và `SLP_S5#` **[I]**. Chân này có xuống thấp khi vào S0i3 trên board này không: **[U]**.
- **Windows không đóng băng ứng dụng khi ngủ vì `dam` bị tắt.** `drivers.csv` của cả bốn báo cáo ngày 24/12/2026 ghi `dam` (Desktop Activity Moderator) là `Disabled`, `Stopped` **[V, dump]**. Mặc định của Windows 11 là System. Theo Microsoft, đây là thành phần tạm dừng mọi ứng dụng desktop trong Modern Standby. Vì vậy game vẫn chạy khi ngủ **[I]**. Ai tắt nó: **[U]**; `NetBT`, `tcpipreg`, `UCPD` cũng bị tắt, nên có thể do công cụ tinh chỉnh Windows, hoặc do Windows được cài khi BIOS còn chọn S3 **[I]**. Cách sửa: [freeze_apps.bat](tools/freeze_apps.bat).
- **Bật lại `dam` thì ứng dụng bị đóng băng thật [V, ảnh chụp máy thật, 25/12/2026].** FurMark đang chạy, dùng pin: ngủ 161 s, đóng băng 156 s, quạt êm đi. Nhạc trong trình duyệt cũng dừng khi ngủ (người dùng báo). Người dùng được hướng dẫn thử ở mức `C`. Khi cắm sạc cũng `PROGRAMS FREEZE`, quạt êm (người dùng báo). Ngủ 3 phút với EC bản 6 sau khi bật `dam`: quạt tắt, nhiệt độ không vọt lên (người dùng báo).
- **Không tin số W của giấc ngủ ngắn.** Ở các lần đo đã xem, pin chỉ báo theo bước khoảng 439 mWh (1 % của 43924). Một bước trong 161 s cho đúng 9,8 W, trong 207 s cho đúng 7,6 W. Muốn đo công suất phải ngủ ít nhất 20 phút **[V, tính lại từ báo cáo]**.
- Mọi lần đo ngủ ở trên đều làm khi `dam` tắt, nên nó có thể góp phần vào các lần đánh thức chưa rõ nguồn **[I]**. Đo lại sau khi bật `dam`, trước khi xét tiếp `AZAL`.
- **Thử ngủ khi có tải nặng thì boot thẳng Windows bằng F7**, không qua loader: không có `UPHK` nên EC giữ đường cong quạt gốc.
- Bảng `CPMMSLPI` được nạp, `MSLPIDIS` không được nạp **[V, dump]**.

**Linux tự khởi động lại khi thiếu `acpi=strict`.** Nhiều người dùng Slide báo lỗi này, và báo `acpi=strict` là hết ([ChimeraOS #892](https://github.com/ChimeraOS/chimeraos/issues/892)). Người dùng của máy này cũng báo vậy (25/12/2026).

- `acpi=strict` chỉ tắt chế độ slack của ACPICA và đổi vài kiểm tra trong `pci_link.c` **[V, đọc mã kernel 7.4]**. Ở chế độ slack, method không có `Return` vẫn trả 0 hoặc giá trị cuối.
- Đã soát 28 bảng của máy, chỉ thấy hai khác biệt có tác dụng khi Linux đang chạy:
  1. `ACAD._PSR` rỗng: slack báo luôn không cắm sạc, strict thì driver không nạp. Nhóm `ac` đã sửa.
  2. **Heartbeat của AMD PMF.** Bảng `$AE0` trong `AmdCpmPmfBoardPeim` (TE `0x18B0`) có mặt nạ hàm `0x42C3` và chu kỳ `3Ch` = 60 giây **[V]**. Mặt nạ này không có hàm 4, nhưng `amd_pmf` chỉ xét chu kỳ khác 0. Mỗi lần gọi, `APX4` ghi `D6040000h + n` ra cổng `0x80`. Slack: driver nhận được giá trị nên hẹn lần sau, mãi mãi. Strict: không có giá trị nên dừng sau lần đầu **[V, `acpiexec` với bảng của máy, và đọc mã driver]**.
- **Chưa chứng minh heartbeat làm máy khởi động lại [I].** Không thấy mã EC hay bẫy SMM nào phản ứng với cổng `0x80`; bẫy duy nhất đã đọc là `0x2EB`. Mã `0x00080800` mà cộng đồng ghi được cũng xuất hiện khi khởi động lại bình thường, nên không nói lên nguyên nhân.
- Nhóm `heartbeat` đặt chu kỳ bằng 0, nên driver không gửi heartbeat. Mọi hàm `APX*` chỉ ghi mã debug ra cổng `0x80` **[V]**, nên không mất chức năng nào. Bảng của máy đã được loader vá đúng trong QEMU **[V, QEMU]**. Chưa chạy trên máy thật; driver PMF của Windows với chu kỳ 0: **[U]**.
- Cách thử: boot Ubuntu bằng loader mới, bỏ `acpi=strict`, dùng vài giờ. Nếu vẫn bị, thêm `modprobe.blacklist=amd_pmf`: hết lỗi thì còn thứ khác trong driver này, không hết thì heartbeat không phải nguyên nhân.

**Linux thức dậy màn đen, quạt vẫn quay (người dùng báo, 25/12/2026). Đã sửa trong loader: giữ cổng PCIe `GP18` ở D0 [V, máy thật, 28/12/2026]. Nguyên nhân gốc có vẻ là lỗi firmware SMU [I].**

Log ngày 28/12/2026 (Ubuntu, kernel `7.0.0-56`, `acpi=strict`, có bảng `UPHK`) **[V, log máy thật]**:

- Bước 1 (chỉ driver) đạt 4 lần. Bước 4 (ngủ thật, thức bằng nút nguồn) có `START`, không có `BACK`. Bước 2 và 3 người dùng chưa chạy.
- Script ghi `BACK` và `sync` ngay khi kernel thức xong. Vì vậy kernel chưa thức xong, hoặc SSD không ghi được nữa. Không phải chỉ mất hình. Điều này cũng loại giả thuyết nhóm `button` làm Ubuntu cho ngủ lần hai.
- SSD là MAXIO MAP1602 (`1e4b:1602`). Bảng `NVME` có `StorageD3Enable` và nguồn `P0NV`, nên Linux tắt hẳn SSD khi ngủ **[V]**. Một người dùng Slide khác báo SSD cùng chip không tỉnh lại sau khi ngủ ([ayaneo-slide-linux-fixes](https://github.com/jshsakura/ayaneo-slide-linux-fixes)), chưa rõ nguyên nhân. SSD chết giải thích được việc thiếu `BACK`, nhưng không giải thích được màn đen **[I]**.
- Khi FADT bật Modern Standby, `amdgpu` ngủ theo nhánh S0ix. Ở chế độ S3 của BIOS, nó bỏ qua bước ngủ này **[V, đọc mã kernel 7.4]**. Báo cáo ngủ tốt có ghi chế độ của cộng đồng là ở chế độ S3, nên không so được với máy này.
- Đã loại: SMI `0xD1` của NVMe, vì `WD3C` không bao giờ bằng 1 **[V]**.
- **Log thứ hai (09:14 ngày 28/12/2026), không còn `acpi=strict`, `heartbeat fix: active`, loader mới từ USB [V, log máy thật]:** bước 1 và bước 2 đạt. Bước 3 (ngủ thật 30 giây, thức bằng đồng hồ) có `START`, không có `BACK`. Vậy lỗi không cần nút nguồn. Bước 2 đã đi qua mọi driver, tắt/bật nguồn `P0NV` của SSD và các thông báo `_DSM`, nên chỉ còn phần ngủ thật là chưa đạt lần nào; nghi ngờ SSD yếu đi. Bước 2 chỉ kéo dài khoảng 1 giây vì có ngắt chờ sẵn.
- **Số đếm của `UPHK` sau lần treo đó: `0 2 2 2 1 46 90 47 0 0` [V, máy thật].** Thứ tự: cờ, tắt màn hình, standby, low power, wake, nhiệt độ lúc thức, cờ lúc thức, nhiệt độ cao nhất, giây, `0xB9`. Hai lần ngủ (bước 2 và 3), một lần thức (bước 2). Vậy ở bước 3 Linux **không tới được thông báo 8**, tức treo trước khi đánh thức bất kỳ driver nào, và `pm_trace` không giúp được. Các số này còn sau khi treo, giữ nút nguồn và khởi động lại. Đọc bằng `sudo modprobe ec_sys; sudo od -An -tu1 -j176 -N10 /sys/kernel/debug/ec/ec0/io`. Ô giây sai trên Linux: `Timer` dùng jiffies, không chạy khi ngủ **[V, đọc mã]**.
- Giữa thông báo 5 và 8, thứ duy nhất bước 2 không có là vòng `s2idle`, nơi CPU nghỉ và chip vào S0i3. Lệnh báo SMU vào/ra (`amd_pmc`) đã chạy được ở bước 2 **[V, đọc mã]**.
- **Firmware SMU của BIOS này là 76.18.0** (byte `00 12 4C 04` tại `0x154160` và `0x5E3160`, giống nhau ở ba ROM và dump máy thật) **[V]**. Công cụ [amd-debug-tools](https://pypi.org/project/amd-debug-tools/) của AMD cảnh báo "Platform may hang resuming" cho Phoenix (`0x19`, model `0x74`/`0x78`) khi SMU từ 76.18.0 đến 76.60.0, và khuyên nâng firmware hoặc thêm `pcie_port_pm=off` **[V, đọc mã công cụ]**. Máy này là model `0x74` **[V, log]**. SMU nằm trong vùng PSP có chữ ký, không tự thay được. Không tìm thấy BIOS mới hơn 20240606 (28/12/2026).
- Phép thử `ports`: ghi `d3cold_allowed` = 0 cho mọi thiết bị sau cổng PCIe, nên cổng ở lại D0 **[V, đọc mã]**. Khác `pcie_port_pm=off` ở chỗ hai cổng USB4 trống có `HotPlugSupportInD3` vẫn có thể ngủ, và SSD giữ nguồn `P0NV`. Nếu `ports` treo mà `shallow` không treo, thử thêm đúng `pcie_port_pm=off` trước khi loại hướng này.
- **Kết quả `ports` [V, máy thật, 28/12/2026]:** cùng lệnh `rtcwake -m freeze -s 30`, ngủ và thức được 3/3 lần, `last_hw_sleep` = 29963500, 29991912, 29352019 µs, tức chip vào S0i3 gần suốt. Không giữ cổng thì đã treo ở cả hai lần ngủ thật có log. Phép thử đổi hai thứ cùng lúc (cổng ở D0, thiết bị không mất nguồn, gồm SSD), nên chưa tách được thứ nào quyết định; khớp với cảnh báo của AMD về cổng PCIe. `shallow` không cần thử nữa.
- **Cách sửa phía Linux (người dùng không muốn dùng, muốn sửa trong loader):** file `/etc/udev/rules.d/99-as01-sleep.rules`, một dòng: `ACTION=="add", SUBSYSTEM=="pci", KERNEL!="0000:00:*", ATTR{d3cold_allowed}="0"`. Không cần tham số khởi động. Mỗi bản Linux phải thêm một lần. Quy tắc này, ngủ lâu và thức bằng nút nguồn: chưa thử trên máy thật. Các bản `linux_sleep.sh` cũ ghi `d3cold_allowed` về 1 (cả thảy hoặc riêng SSD), làm mất tác dụng tới lần khởi động lại.
- Phép thử `shallow`: gỡ driver `amd_pmc`, cách mà `Documentation/arch/x86/amd-debugging.rst` của kernel khuyên khi treo lúc vào hoặc ra ngủ. `_DSM` và `UPHK` vẫn chạy nên quạt vẫn tắt.
- **Sửa trong loader: giữ `GP18` ở D0.** Ngày 28/12/2026, sau khi người dùng nhận loader `7a28051b…`: `rtcwake -m freeze -s 30` ngủ và thức được 3/3 lần, `last_hw_sleep` = 30090789, 24564178, 30103240 µs **[V, máy thật, người dùng báo]**. Sau đó ngủ một lần hơn 5 phút cũng thức được, `last_hw_sleep` = 391941466 µs (người dùng được hướng dẫn thức bằng nút nguồn), quạt tắt lúc ngủ (người dùng báo). Bảng đã nạp (có `GP18` trong `/proc/acpi/wakeup`) và `d3cold_allowed` của SSD = 1, tức quy tắc udev không có tác dụng **[V, máy thật, người dùng báo]**. Vậy chỉ giữ `GP18` là đủ; SSD vẫn được phép mất nguồn. Bảng [gp18.asl](tools/acpifix/gp18.asl) thêm ba đối tượng cho `\_SB.PCI0.GP18` (`00:08.2`, phía trên `1022:1502`):
  - Lý do chọn cổng này: kernel có `quirk_tuxeo_rp_d3` (`arch/x86/pci/fixup.c`), giữ ở D0 đúng cổng nằm trên `1022:1502` để tránh treo khi thức từ s2idle, trên laptop TUXEDO có "a specific old BIOS". Trong [luồng thư của bản vá](https://lkml.iu.edu/hypermail/linux/kernel/2412.1/03629.html), chip của máy đó là family 19h model 74h, cùng loại với Slide. Quirk chỉ xét đúng máy TUXEDO nên không chạy ở đây. Cổng `00:08.3` đã có quirk khác (`disabling D3cold for suspend` trong log).
  - `_S0W` = 0 là mức ngủ sâu nhất. Linux chỉ xét nó khi cổng có `_PS0` và `_PRW` hợp lệ **[V, đọc mã]**. `_PRW` = `{8, 4}`, giống `GPP1`, nên không bật thêm GPE nào. Không dùng GPE `0x10`: Linux sẽ thôi tự bật `_E10` của BIOS **[V, đọc mã]**.
  - Đã kiểm: nạp cùng 27 bảng thật của máy trong `acpiexec`, không có lỗi mới **[V]**. Linux 7.3.9 trong QEMU, bảng cùng nội dung gắn vào một card mạng ở `00:08.2`: không có bảng thì ngủ ở `D3hot`, có bảng thì `D0`, bỏ `_PRW` thì lại `D3hot` **[V, QEMU]**. Đó là thiết bị thường, không phải cổng, vì cổng PCIe của QEMU không có D3.
  - Windows không nhận bảng này. Loader gỡ nó nếu trước đó đã thử mở Linux trong cùng lần bật máy **[V, QEMU]**.
  - Kiểm trên Linux: `grep GP18 /proc/acpi/wakeup` phải có một dòng. Trước khi thử phải bỏ quy tắc udev ở trên, nếu không thì không biết cái nào có tác dụng.
  - Nếu vẫn treo, thử riêng từng cổng: ghi `0` vào `d3cold_allowed` của các thiết bị ngay dưới một cổng rồi `rtcwake -m freeze -s 30`.
- **Phương án dự phòng, không làm:** loader đổi `_HID` `AMDI0009` của `PEP` khi mở hệ không phải Windows: `amd_pmc` không nạp, còn `_CID` `PNP0D80` giữ `_DSM` **[I]**. Mất ngủ sâu nên tốn pin hơn; một người dùng Slide khác đo khoảng 1,9 W khi ngủ không có S0i3.
- Những người dùng Slide khác báo ngủ và thức được trên Linux đều không có thiết bị `AMDI0009` (BIOS ở chế độ S3), nên chip không vào S0i3.
- So sánh khi cần: boot Ubuntu thẳng bằng F7. Quạt không tắt khi ngủ ở lần thử F7 là bình thường.

**Loader trong ổ trong là bản cũ.** Lần boot 08:20 ngày 28/12/2026 không có USB nào mà vẫn có bảng `UPHK`, và script báo `heartbeat fix: NOT active` **[V, log máy thật]**. Vậy loader đã được cài vào ổ trong, có vẻ trước khi có nhóm `heartbeat` **[I]**. Phải chạy lại script cài từ bộ USB mới, và chỉ bỏ `acpi=strict` khi `log` báo `active`.

**Tay cầm tự ngắt và nối lại khoảng mỗi 1,2 giây trên Linux** (`usb 1-3`, `045e:028e`), ở cả hai lần boot trong log **[V, log máy thật]**. Nguyên nhân: **[U]**.

**Loader** [acpifix](tools/acpifix/acpifix.c), tên trên màn hình "Frog's OS Loader For AS01". Vá bảng ACPI đang chạy trong RAM rồi mở hệ điều hành được chọn, nên bản vá có tác dụng với mọi hệ mở qua nó. Nhóm nào không khớp thì bỏ qua nhóm đó, vẫn mở hệ điều hành. Không ghi file hay SPI. Chỉ mục `D`, `E`, lần mở hệ bị từ chối chữ ký và lần chọn hệ khác lần trước ghi biến UEFI. Bản trước, chạy từ USB với các mức `0`, `A`–`E`, đã chạy trên máy thật. Bản này đã mở được Windows từ USB trên máy thật, và lần đó bị 0x133 (người dùng báo, 25/12/2026); phần tắt ngắt chân 32 thêm sau đó cũng đã chạy trên máy thật **[V, ảnh chụp máy thật]**. Màn hình xoay đúng chiều.

- **Dựng:** `tools/acpifix/build.sh` tạo `out/usb`. Chép mọi thứ trong đó vào gốc USB FAT32 (MBR), hoặc chạy script cài từ đó. `font.bin` do [make_font.py](tools/acpifix/make_font.py) tạo từ `unicode.pf2` của Ubuntu, tức font mà GRUB của Ubuntu dùng: GNU Unifont 8×16, gói Ubuntu ghi giấy phép GPL-2+ **[V]**. Memtest86+ được tải về và kiểm hash. `EXTRA=-DEC_MODEL` tạo bản có EC giả cho máy ảo: không đưa bản đó lên máy thật.
- **Menu:** danh sách hệ điều hành, `Tab` xuống Tools: `A` Memtest, `B` nạp EC gốc, `C` nạp EC đã sửa, `D` sửa lỗi chữ ký, `E` khởi động lại vào Setup (biến chuẩn `OsIndications`, ROM có chuỗi này **[V]**). `R` quét lại mọi ổ. Menu bôi sẵn hệ đã chọn lần trước, chưa chọn lần nào thì bôi mục đầu, rồi **chờ người dùng bấm Enter**. Không đếm ngược, không tự mở (người dùng yêu cầu 25/12/2026).
- **Nhớ hệ đã chọn:** biến `FrogLastSystem` (NV và BS) giữ phân vùng và đường dẫn file, không giữ số thứ tự. Chỉ ghi khi người dùng tự chọn trong menu, hệ đó nạp được, và khác lần trước. Chọn Tools hoặc chọn từ F7 thì không ghi. Ổ của hệ đó vắng mặt thì bôi mục đầu và vẫn nhớ. Đã thử các trường hợp này trong QEMU **[V, QEMU]**. Chưa thử trên máy thật.
- **Tên cũ "Frog's Bootloader":** chỉ còn ở chuỗi `MARK` trong loader và một comment trong script flash EC, đều không hiện trên màn hình. Không đổi `MARK`: loader nhận ra các bản khác của chính nó qua chuỗi này. Tới 25/12/2026 người dùng chỉ chạy loader từ USB, chưa cài vào ổ trong (người dùng báo), nên script cài không cần nhận tên cũ.
- **Tìm hệ điều hành:** `bootmgfw.efi` và các bộ khởi động trong danh sách `LOADERS`, ở mọi thư mục `\EFI`, trên mọi ổ kể cả ổ chứa loader. Tên hiện theo tên thư mục; `\EFI\AS01\names.txt` đổi tên bằng dòng `thư_mục=Tên`. `\EFI\BOOT\BOOTX64.EFI` cũng được liệt kê, trừ khi nội dung giống hệt một hệ đã thấy trên ổ đó hoặc là chính loader. Limine có thể nằm ở đó.
- **Vá:** luôn áp `ac`, `touch`, `button`, `heartbeat`. Thêm bảng `UPHK` ([uphk.asl](tools/acpifix/uphk.asl)) chỉ khi nhận ra EC bản 5 hoặc 6. Bảng này chỉ ghi cờ EC RAM `0xB0` và số đếm (mục 5.10). Khi mở hệ không phải Windows thì thêm bảng `GP18D0` ([gp18.asl](tools/acpifix/gp18.asl)), không phụ thuộc EC. Loader nhận ra Windows theo đường dẫn `bootmgfw.efi`.
- **Nhận ra EC:** hai ảnh cùng báo `0.1B.1`. Loader đặt cờ `0xB0` = `5Ah`, chờ tối đa 10 giây xem `0xB9` khác 0 không, rồi xóa cờ. Chỉ EC bản 5 và 6 ghi ô này. Quạt dừng khoảng 1 giây trong lúc đó **[I]**. EC bản 1 đến 4 hiện là "Original EC".
- **Linux và `UPHK`:** theo `drivers/acpi/x86/s2idle.c`, Linux gọi `_DSM` với revision 0. DSDT trả mặt nạ `03h` cho UUID của AMD, nên chỉ UUID của Microsoft được dùng: ngủ là 3, 7, 5; thức là 6, 8, 4 **[V, đọc mã]**. `acpiexec` cho kết quả đúng **[V]**.
- **Màn hình:** `ScreenRotation` gỡ phần xoay khi rời Setup (sự kiện BeforeBoot của AMITSE, GUID `3677770F-EFB2-43B2-B8AE-B302E9604882`) **[V, đọc mã]**. Chương trình boot thấy tấm nền dọc 1080×1920, nên loader tự xoay theo `ScreenRotationPolicy` và tự vẽ chữ, mỗi chấm của font thành 2×2 điểm ảnh (`SCALE` trong `acpifix.c`). Font này mới xem trong QEMU **[V, QEMU]**. Chiều xoay đúng trên máy thật **[V, ảnh chụp máy thật]**.
- **Secure Boot:** script cài ký `loader.efi` và `memtest.efi`. Linux dùng khóa của `sbctl`, hoặc `sbsign` với khóa mới. Windows tạo khóa không xuất được. Khóa chưa có trong `db` mà Secure Boot đang bật thì script không cài, chỉ chép `AS01.cer` và in các bước `Append` trong BIOS. **Không ký shell và `ifu.efi` của hãng:** shell có chữ ký tin cậy thì mở được mọi file. Vì vậy phải tắt Secure Boot khi nạp EC.
- **Chạy từ USB với Secure Boot:** `build.sh` ký `BOOTX64.EFI` và `memtest.efi` khi có khóa ở `~/.config/frogs-os-loader` trên máy dựng (`db.key`, `db.pem`, tạo ngày 25/12/2026, CN "Frog's OS Loader key"), và chép chứng chỉ ra `EFI/AS01/AS01.cer`, SHA-256 `b5be101cf8bd253421beadda7e71064110ab71ddf0c8c1bb0a63959eeb81972d`. Không có khóa, hoặc dựng với `EXTRA`, thì không ký. **Không tạo lại khóa**: phải enroll lại. Không commit khóa. Đã thử trong QEMU với chứng chỉ này trong `db`: bản ký chạy, bản không ký bị từ chối **[V, QEMU]**. Chưa enroll trên máy thật.
- **Enroll trong BIOS [V, đọc IFR và chuỗi của Setup]:** Security > Secure Boot > `Secure Boot Mode` = Custom > Key Management > `Authorized Signatures (db)` > `Append`. BIOS hỏi `Press 'Yes' to load factory default ... or 'No' to load it from a file on external media`: chọn **No**. **Không chọn `Update` hay `Delete`**: `Update` có vẻ thay cả `db` **[I]**. Cùng trang có `Export Secure Boot variables` để sao lưu và `Enroll Efi Image` để thêm hash của một file.
- **Mục `D`:** thử `LoadImage` từng hệ, hỏi `Y` cho từng file bị từ chối. File được chấp nhận theo đúng SHA-256, lưu trong biến `FrogAllowedFiles` chỉ có thuộc tính NV và BS, nên hệ điều hành không ghi được; loader bỏ qua biến có thuộc tính khác. Loader móc vào `Security2` và luôn hỏi firmware trước. Cập nhật hệ đó thì phải cho phép lại. Việc này nới Secure Boot cho đúng các file đó. File bị từ chối trong lúc mở một hệ, kể cả kernel do bộ khởi động của hệ đó nạp bằng `LoadImage`, được nhớ qua lần khởi động lại trong biến `FrogRefusedFiles` (cũng NV và BS) để `D` hỏi. Làm xong, `D` tự khởi động lại máy, vì các file vừa nạp thử làm đổi số đo TPM.
- **Giới hạn của `D`:** `shim` và GRUB tự kiểm kernel bằng cách riêng, không qua `Security2`. Lỗi `bad shim signature` hoặc `prohibited by secure boot policy` phải sửa bằng MOK hoặc ký lại kernel **[I]**.
- **Mục `D` và menu F7:** với hệ đã cho phép, `D` đổi mục `Boot####` của nó để đi qua loader, hoặc thêm mục mới nếu chưa có. Mục cũ được giữ nguyên bên trong mục mới. Trong `D`, bấm `X` để quên mọi file và trả lại mục cũ. Phải bấm `X` trước khi gỡ loader; script gỡ sẽ dừng nếu còn mục như vậy. BIOS thật có giữ các mục này không: **[U]**.
- **Đã thử trong QEMU, Secure Boot bật [V, QEMU]:** boot hệ có chữ ký; từ chối hệ không ký; cho phép bằng `D` rồi boot từ menu và từ mục `Boot####`; bộ khởi động treo vì kernel không ký, sửa bằng `D` sau khi bật lại; `E` vào Setup của firmware ảo; danh sách giả mạo từ hệ điều hành bị bỏ qua; `X` trả lại mục cũ đúng từng byte. Các hệ điều hành đều là file khởi động giả. Chưa thử Windows hay Linux thật.
- **Nạp EC (`B`, `C`):** loader kiểm CRC32 của file, phiên bản EC, sạc, pin từ 50 %, quạt ở chế độ tự động, rồi bắt gõ `FLASH`. Không chặn theo nhiệt độ (người dùng yêu cầu). Shell và `ifu` của hãng trong `\EFI\AS01\ecflash` đọc EC trước, so với hai ảnh được phép (`EXPECT1.bin`, `EXPECT2.bin`), không khớp ảnh nào là dừng. Cách này đã nạp thành công trên máy thật với bản loader trước (24 và 25/12/2026).
- Shell của hãng báo `mm: Invalid data width` với `mm 66 DD -w 1 -io` **[V, QEMU]**, kể cả khi ghi vào RAM thường. EC tự đặt `0x009F = 4Fh` khi khởi động nên không ảnh hưởng.
- Bản loader cũ có mục `F` dừng quạt 10 giây; đã chạy trên máy thật (24/12/2026), quạt dừng hẳn (người dùng nghe).
- Boot qua loader làm đổi số đo TPM, nên BitLocker có thể đòi recovery key, và đòi lại khi đổi giữa hai đường mở Windows (loader và F7) **[I]**. Lưu khóa trước.

**ROM mod:** `tools/build_bios_acpi.py` nhận dump hoặc ROM 32G, chỉ ghi vào `as01-dump-*/`. Mặc định vá cả năm nhóm: `ac`, `touch`, `button`, `heartbeat` và `signal`. Có đủ năm nhóm thì không cần USB nữa, trừ khi muốn nạp EC. **Không flash:** ảnh phá chữ ký capsule, FV chính không có bản dự phòng, chưa có đường cứu.

- `signal` chỉ dành cho ROM (`ROM_GROUPS` trong `patch_acpi.py`), không đưa vào `GROUPS` vì loader đếm menu theo `GROUPS`. DSDT `[0x8244, 0x827D)`, 57 byte: `EC0.SECC`, `ECMD`, `ECWT` không có nơi gọi trong ROM lẫn trong bảng đang chạy **[V, dump]**, thay bằng `Field` cho EC RAM `0xB0` và method `UPHK`: 5, 7 đặt cờ `5Ah`; 4, 8 xóa; 0, 3, 6 giữ nguyên. Không có số đếm `Last standby`.
- Ảnh dựng từ dump ngày 23/12/2026, trước khi có nhóm `heartbeat` (lệnh cũ ứng với `ac touch button signal`): `as01-dump-acpi/bios-4fix-DO-NOT-FLASH.rom`, SHA-256 `e5dada4d8f05b9bc27a24a00fd4406a4c65a821f3e100213183db7e190a3afc4`, đầu vào `87da53681c598dc820c54d864da1772569eb46cd38b60c924ab1bc8f3b2f1d7d`. Mọi byte ngoài `[0x10D25F0, 0x12523E4)` giữ nguyên, thông báo UEFIExtract giống ảnh vào, dịch ngược hai bảng chỉ khác đúng chỗ vá, DSDT đã vá chạy đúng trong `acpiexec` **[V]**.
- **Không dùng ảnh này để flash thật.** Dump đó có `AMD_PBS_SETUP[0x38]` = 0, tức chụp trước khi bật Modern Standby **[V, dump]**. Nạp cả ảnh sẽ mất cài đặt ngủ và đưa fTPM về trạng thái cũ. Phải dump mới rồi dựng lại, và chỉ nên ghi các khối `[0x10D0000, 0x1260000)`.
- `button` trong ROM không xét FADT như loader. Nếu Setup về mặc định (S3), phải bật lại Modern Standby.
- Loader không thêm `UPHK` khi DSDT đã có sẵn **[V, QEMU]**. Bản cũ hơn `6718d456…` **không được dùng mức `D`, `E`** trên BIOS đã vá: khai báo trùng method.
- **BIOS có tự kiểm vùng này không?** Không thấy SHA-1/256/384/512 của FV chính, file nén hay các dải lân cận trong ROM và 1853 phần đã giải nén **[V]**. Mục BIOS type `62h` trỏ tới `0x1A02000` và `0x1D02000`, không gồm FV chính **[V]**. Dump có chữ ký capsule không hợp lệ mà máy vẫn khởi động (mục 4.3). Vì vậy ảnh có vẻ khởi động được **[I]**. Các module TCG ở PEI có nhắc kích thước FV chính, nên số đo TPM sẽ đổi và BitLocker có thể đòi khóa **[I]**.

---

## 5. EC

### 5.1 Bố cục file **[V]**

| File offset | CODE | Nội dung |
|---|---|---|
| 0x00000–0x07FFF | 0x0000–0x7FFF | vùng chung |
| 0x08000–0x0FFFF | 0x8000–0xFFFF | bank 0 |
| 0x10000–0x17FFF | 0x8000–0xFFFF | bank 1 |
| 0x18000–0x1FFFF | 0x8000–0xFFFF **[I]** | byte đầu `22h` (`RET`), còn lại FFh **[V]**. Không có thunk chọn bank 2. **Không trống khi chạy**: EC tự xóa và ghi `0x1B000–0x1FFFF` (mục 5.8) |

- Vùng chung và bank 0: file offset = địa chỉ CODE. Bank 1: file offset = CODE + 0x8000.
- Thunk gọi chéo bank: `[0x3050, 0x361D)` (297 mục × 5 byte, 290 đến bank 0, 7 đến bank 1). Bảng switch Keil `?C?CCASE`: 0x4416. Gọi con trỏ hàm `?C?ICALL`: 0x443C, dùng cho bảng ngắt, hai bảng 0x2A48 và 0x2CCB (có vẻ của bàn phím **[I]**) và chuỗi nguồn (0x3664–0x3793).
- Bảng ngắt: `[0x06CA, 0x084A)`, 192 địa chỉ 2 byte big-endian, chọn theo XDATA `0x1110` tại `0x0610–0x0627` **[V]**.
- Header `0x40–0x5F` gồm chuỗi A5h, các byte cấu hình và `ITE EC-V14.6`. Không sửa. Ý nghĩa từng byte **[U]**, trừ việc EC tự đổi byte `0x4D` từ `7Fh` sang `00h` (mục 5.8).
- Các dải FFh trong file gốc gồm 0x5000–0x7F7F (vùng chung), 0xFCEE–0xFFFF (bank 0), 0x11960–0x17FFF (file offset, bank 1). Đã kiểm tra toàn FFh **[V]**; EC có đọc vùng này làm dữ liệu hay không thì chưa loại trừ **[U]**.
- Không tìm thấy checksum ở cuối image. EC có tự kiểm tra ở chỗ khác hay không: **[U]**.

### 5.2 Luồng chính

Vector 0x0000 → reset 0x0070 → init 0x00D2 → main 0x0400 → vòng lặp 0x04AB → dispatcher 0x0D88 (cờ 26h.x/27h.x) → tác vụ định kỳ 0x0E9D.

**Nhịp khoảng 1 ms [I].** `0x0E9D` chạy mỗi nhịp; tác vụ quạt chạy mỗi 1000 nhịp, `0x0FAB` mỗi 60 lần như vậy **[V]**, có vẻ là giây và phút.

**Trạng thái nguồn, XDATA `0x00B0` [V].** `0xA069` chạy mỗi nhịp, xét `0x1604` bit 1 (có vẻ là `SLP_S3#`) và `0x1609` bit 6 (có vẻ là `SLP_S5#`) **[I]**, rồi ghi mã chuyển; `0xC76B` chạy bảng các bước, mỗi mục 5 byte (con trỏ thunk, thời gian chờ, kiểu).

| Mã | Khi nào | Bảng | Các bước chính |
|---|---|---|---|
| `82h` (vào S3) | trạng thái 1 hoặc 2, bit 1 = 0, bit 6 = 1 | `0x36EB` | xóa `1606.2`, `1606.4`, `1602.1`, `1609.7`, `1604.2`; `0x163E` = `80h`; trạng thái 3 |
| `83h` (ra S3) | trạng thái 3, bit 1 = 1 | `0x372C` | đặt lại các bit trên |
| `84h` (vào S5) | cả hai bit = 0 | `0x36A5` | |
| `81h` (lên S0) | trạng thái 4 hoặc 5, cả hai bit = 1 | `0x361E` | |

`82h` không chờ lọc nhiễu. Nếu chân này xuống thấp khi vào S0i3 thì EC cắt nguồn sau vài ms. Windows đã vào ngủ sâu 352 lần, tổng 33,6 giây, mà vẫn chạy (mục 4.9), nên có vẻ S0i3 không hạ chân này **[I]**. **Không vá EC theo giả thuyết "EC nhầm S0i3 với S3".**

Từ vector reset, `0x2951` và `0xE1DC` xóa XDATA `0x0000–0x0FFF` và `0x9000–0x97FF` về 0 **[V]**. Mọi giá trị host đã đặt trong hai vùng này đều mất: UMA `0x049F/0x04A0`, cờ quạt `0x91C8`, ngưỡng sạc `0x91D1`, cờ LED `0x9187`. Nhánh `FC` của chế độ flash nhảy thẳng về 0x0400 nên không chạy bước xóa.

### 5.3 Giao tiếp với host

**ACPI EC RAM: offset `N` = XDATA `0x0400 + N`** (đọc 0xDD5D, ghi 0xDD70). Sau ghi, `0x64` và `0x65` còn gọi xử lý riêng tại `0xD95A` và `0xD992` **[V]**.

**I2EC qua port 4E/4F [I]**. Các offset 87, 86, C6, D1 cho thấy host `0xD1xx` có thể ánh xạ đến XDATA `0x91xx`. Chưa xác minh cả cửa sổ. Driver `ayaneo-platform` nhận Slide bằng DMI board vendor `AYANEO`, board name `AS01`. Hàm `ayaneo_check_charge_control` so hai byte đầu phiên bản với `00 1B` và chấp nhận kết quả ≥ 0.

**Tránh nhầm địa chỉ.** ACPI offset `0xD1` tới XDATA `0x04D1`, khác XDATA `0x91D1`. Lệnh `DD/DE` tác động `0x009F`, khác `0x049F` của UMA.

Trình tự truy cập một byte, theo driver đó (`HI` = 0xD1, `LO` = offset):

```c
outb(0x2e, 0x4e); outb(0x11, 0x4f); outb(0x2f, 0x4e); outb(HI, 0x4f);   // địa chỉ cao
outb(0x2e, 0x4e); outb(0x10, 0x4f); outb(0x2f, 0x4e); outb(LO, 0x4f);   // địa chỉ thấp
outb(0x2e, 0x4e); outb(0x12, 0x4f); outb(0x2f, 0x4e);
if (write_requested) outb(val, 0x4f);
else val = inb(0x4f);
```

Chuỗi này không nguyên tử. Driver giữ ACPI global lock trong lúc truy cập; phần mềm khác cũng phải khóa tương tự và không chạy song song với driver hay AYASpace.

Nguồn: [ayaneo-platform](https://github.com/ShadowBlip/ayaneo-platform/blob/main/ayaneo-platform.c), [ayaneo-ec](https://github.com/torvalds/linux/blob/master/drivers/platform/x86/ayaneo-ec.c).

Lệnh qua port 66h ở chế độ thường. Tại `0x088A` dispatcher gọi `0x0A06`, sau đó `0x088F` gọi phần OEM `0xDC6C` qua thunk nếu hàm đầu trả về **[V]**.

| Lệnh | Tác dụng |
|---|---|
| 80 / 81 / 84 | đọc / ghi / query |
| 82 / 83 | bật / tắt burst. `82` còn đặt bit 7 của XDATA `0x00D0` tại `0xDCAE`. `83` không xóa bit này |
| 86 / 87 | bật / tắt ACPI mode (0x00D0 bit 7) |
| A1 | đọc TESR (ECRAM 0x22) |
| E1 / E2 | bật / tắt ECRAM 0xF9 bit 0 |
| **DC** | **vào chế độ flash. Không tự gửi.** Ngoại lệ duy nhất là `dump_ec.nsh` (mục 3), khi người dùng yêu cầu |
| DD / DE | đặt XDATA 0x9F = 4F / 0F (dùng quanh lúc flash). Khởi động thường đặt sẵn `4F` (`0x294E → 0x8C86`, R7 = 0) **[V]** |
| F0 | ghi FFh vào XDATA 0x00FC tại 0x0901, mục đích **[U]** |
| **FC rồi FD** | `FC` đặt cờ, `FD` khi cờ bật dẫn đến vòng lặp tại 0xDC66 **[V]**, reset EC **[I]** |

**Sau `DC` bảng trên không còn áp dụng.** `0x8A74` gọi `0x800C`, ghi ACK `33h` tại `0x8018–0x801A`. Trong vòng này, `FC` dẫn về main `0x0400`, `FE` ghi các thanh ghi `0x1F01/0x1F06/0x1F07` rồi dừng ở vòng chờ tại `0x8124` **[V]**, có vẻ để watchdog reset EC **[I]**. Không tự gửi các lệnh này.

Vòng `0x801B` là cầu nối SPI thô qua `0x103B–0x103F` **[V]**: `01` kết thúc giao dịch và nạp vùng flash từ XDATA `0x9F`, `02` bắt đầu giao dịch, `02` và `03` đều gửi byte kế tiếp ra flash, `04` đọc một byte, `05` xóa `0x103D/0x103E` về 0. **EC không lọc opcode**, nên phần mềm trên host quyết định đó là đọc hay xóa. `FC` đặt `0x0045 = 33h`; `0x9000` thấy giá trị này thì đi nhánh khởi động ấm `0x045C`, không xóa XDATA **[V]**.

**Có đường vào chế độ flash thứ hai [V].** EC nhận lệnh từ một kênh host khác qua thanh ghi `0x1510/0x1511/0x1514` (hàm `0xFB0B`). Lệnh `DC` trên kênh này gọi `0xDDBC`: trả `33h` rồi chạy vòng lặp flash riêng, cũng có `FC` về `0x0400` và `FE` kết thúc bằng vòng chờ. Cổng host tương ứng có vẻ là `68h/6Ch`, cặp mặc định của kênh PM thứ hai trên chip ITE **[I]**. Không gửi byte thử nào tới hai cổng này.

### 5.4 EC RAM

| Offset | Ý nghĩa |
|---|---|
| 0x00–0x02 | `00 1B 01` do hàm 0xF136 khởi tạo. Hàm bỏ qua 0x03 và ghi 0 vào 0x04 |
| 0x05–0x0B | giá trị khởi tạo `E8 07 06 1B 0B 3A 2B` (năm little-endian). Xem lưu ý 0x07 ở mục 4.8 |
| 0x6B | nhiệt độ điều khiển quạt (đọc qua SMBus 0x98) |
| 0x70 | nhiệt độ cho hai kênh PWM phụ |
| 0x76 / 0x77 | RPM quạt, byte cao / byte thấp |
| 0x80 | bit 0 có AC, bit 1 có pin |
| 0x88–0x89 | B1FC, dung lượng khi đầy (little-endian) |
| 0x8C–0x93 | 8C trạng thái, 8D–8E dòng, 8F–90 dung lượng còn lại, 91–92 điện áp, 93 phần trăm |
| 0x9F / 0xA0 | UMA size (MB) mà BIOS đọc khi boot (mục 4.6) |

Thanh ghi 0x1E, 0x4A, 0x4B của driver Linux `ayaneo-ec` **không có tham chiếu trực tiếp** trong EC này. Đừng giả định chúng hoạt động trên Slide.

### 5.5 Quạt

Luồng `0x0FA2 → 0xA28A → 0xA2B4 (LJMP) → 0xA5D4`. Thứ tự ưu tiên ghi XDATA `0x1804` theo mã **[V]**. T là byte EC RAM `0x6B`, đơn vị °C **[I]**. Dùng dòng khớp đầu tiên.

| Điều kiện | PWM |
|---|---|
| XDATA 0x91C8 = A5h | trả về ngay, không ghi PWM |
| XDATA 0x00B0 ≠ 1 | 0 |
| ACPI mode tắt | 0x80 |
| T ≤ 50 °C | 0x4D (77) |
| 51–69 °C | `(9·T + 0x8B) & 0xFF`, tức 86 đến 248 |
| T ≥ 70 °C | 0xFF |

- **An toàn nhiệt.** Nhánh A5h bỏ qua cả xử lý nhiệt cao và trạng thái máy. Ánh xạ cờ `0x91C8` sang host `0xD1C8` **[I]**. HandheldCompanion khai báo Slide dùng đúng `0xD1C8 = A5h` và PWM tại `0x1804` ([CEii](https://github.com/Valkirie/HandheldCompanion/blob/main/HandheldCompanion/Devices/AYANEO/AYANEODeviceCEii.cs)), nên `0x1804` có vẻ là quạt chính **[I]**. Không ghi thử `0x1804` qua host hoặc bật chế độ tay khi chưa xác minh đường điều khiển và cách tự trả về tự động nếu phần mềm treo.
- **Không có đường tự trả về.** `0xA5D4` là nơi duy nhất nạp địa chỉ `0x91C8`. Không thấy mã nào xóa cờ khi host treo, chỉ reset EC mới xóa **[V, trong mã đã duyệt]**. Khi cờ còn A5h, PWM giữ nguyên giá trị cuối dù nhiệt độ tăng.
- **Đọc cảm biến.** Tại `0xA683` EC xóa `0x9300`, gọi `0x1769` rồi chép byte này vào `0x046B` mà không kiểm tra trạng thái ngay tại nơi gọi. Nếu giao dịch lỗi và bộ đệm vẫn là 0 thì T = 0 và PWM = 77, tức **quạt chạy chậm khi mất cảm biến** **[I]**. Kiểm tra cả T = 0, 50, 51, 69, 70, 255 và hai giá trị cờ khi mô phỏng.
- Địa chỉ `0x1804` còn xuất hiện ở 5 chỗ ngoài mã đã duyệt (file offset 0xA476, 0xA579, 0xCAD0, 0xCB6B, 0xCB8B). Không tìm thấy lệnh hay con trỏ nào dẫn tới chúng; chưa chứng minh là mã chết.
- 0xA57E (PWM 0x1803) và 0xA62D (PWM 0x1807) chạy theo ECRAM 0x70; chúng điều khiển linh kiện gì: **[U]**.
- `0xA28A` đọc `0x181F/0x181E`, gọi `0xA47D` rồi ghi kết quả byte cao trước tại `0x0476/0x0477`. Bảng GPIO đặt GPD6 và GPD7 (`0x162E`, `0x162F`) là input **[V]**, nên có vẻ EC không đếm được tốc độ quạt và RPM luôn bằng 0 **[I]**.

### 5.6 Sạc và bypass

Luồng `0x0F8A → 0xA1A3 → 0xABCB`. Tại `0xAC3E–0xACA4`, EC chọn giá trị gửi thanh ghi `14h` theo `L = XDATA[0x91D1]` **[V]**. Ánh xạ host `0xD1D1` **[I]**. Giả sử L ổn định trong lần đọc.

| Giá trị | Kết quả |
|---|---|
| 0 hoặc > 100 | bỏ hai phép kiểm ngưỡng, chọn dòng theo trạng thái máy |
| 1–100 | chọn dòng 0 nếu `XDATA[0x0493] ≥ L` hoặc `R ≥ ((F // L) × 100) mod 65536`. Nếu cả hai sai, chọn dòng theo trạng thái máy |

- R và F là u16 big-endian tại XDATA `0x0512` và `0x0514`. Hàm `0xB8C1` và `0xB867` chép chúng sang B1RC và B1FC. B1RC có thể được chỉnh tiếp. Tại `0xAC6D` gọi chia nguyên `0x436A`, sau đó nhân 100 bằng `0x4358` giữ 16 bit thấp, rồi so unsigned ở `0xBB6A` **[V]**.
- `ayaneo-platform` dùng `01h` để bật bypass và `65h` (101) để tắt. Với L = 1, phần trăm ≥ 1 luôn chọn dòng 0. Ở 0% còn phụ thuộc phép so thứ hai. Chưa chứng minh chip tách pin vật lý, dòng đo thực bằng 0 hay mọi ngưỡng đều hoạt động như phần trăm mong muốn **[U]**.

- **Phép kiểm thứ hai có lỗi số học.** `(F // L) × 100` tràn 16 bit khi `F // L ≥ 656`, nên L nhỏ có thể ngừng sạc sớm ngoài ý muốn. F = 0 (mất dữ liệu pin) cũng luôn chọn dòng 0. Với L không gây tràn và nhỏ hơn 100, phép này gần như không bao giờ đúng; ngưỡng thực tế là phần trăm ở `0x0493`.
- Không có vùng trễ: pin tụt 1 % dưới L là sạc lại. Reset EC đưa L về 0, tức bỏ giới hạn.

Giá trị thô cho SMBus `0x12` **[V]** gồm `15h = 13200`, `14h = 0` hoặc `1100/2500`, `3Fh = 3250/5000` (lần lượt `0x00B0 = 1` / khác 1). Cách hiểu là điện áp mV, dòng sạc mA và giới hạn đầu vào mA **[I]**. Ngoài ra EC ghi `12h = 645Eh`, `38h = 0304h`, và đọc `FEh`, `FFh` vào XDATA `0x05D8–0x05DB`. Không thấy mã so sánh hai ID này.

Địa chỉ `12h` và bộ thanh ghi `12/14/15/38/3F/FE/FF` khớp [TI BQ24780S](https://www.ti.com/document-viewer/BQ24780S/datasheet/detailed-description) **[I]**. Xác nhận bằng mã trên chip, hoặc `FEh = 0040h` và `FFh = 0030h`. Nếu đúng chip này:

- Bước dòng sạc 64 mA, điện áp 16 mV, dòng vào 128 mA, tính với điện trở đo 10 mΩ. Điện trở thật trên board **[U]**, nên dòng thật có thể khác.
- `645Eh` đặt watchdog 175 s. Nếu EC ngừng ghi `14h`/`15h` quá thời gian đó, chip dừng sạc. EC mod không được bỏ nhịp ghi này hoặc tắt watchdog.
- `38h = 0304h` là mặc định `0384h` nhưng tắt giới hạn dòng qua chân ILIM. Khi đó dòng sạc chỉ còn do thanh ghi quyết định.

> **Cảnh báo:** không tăng điện áp hoặc dòng sạc khi chưa có datasheet của cell pin và chip sạc. Pin lithium sạc quá áp có thể cháy.

### 5.7 LED

Hàm 0xB018. Khi XDATA `0x9187 == 0xA5` (host 0xD187 **[I]**), EC bỏ chế độ tự động và chỉ làm theo yêu cầu của host. Có bốn nhóm, mỗi nhóm 22 byte (thanh ghi `00h–15h`) và một byte kích hoạt. Ghi 1 để chạy; EC xóa về 0 khi xong **[V]**:

| Dữ liệu (XDATA) | Byte kích hoạt | Hàm | Chiều | Dùng trong driver Linux |
|---|---|---|---|---|
| 0x9150–0x9165 | 0x9166 | 0xB51C | đọc từ chip LED về XDATA | không |
| 0x9170–0x9185 | 0x9186 | 0xB54E | ghi ra chip LED | LED phải |
| 0x9190–0x91A5 | 0x91A6 | 0xB580 | đọc từ chip LED về XDATA | không |
| 0x91B0–0x91C5 | 0x91C6 | 0xB5B2 | ghi ra chip LED | LED trái |

Mỗi lần kích hoạt nhóm ghi, EC gửi đủ 22 byte, kể cả byte host chưa đặt (bằng 0 sau reset EC).

Ở chế độ tự động, LED chạy theo AC và mức pin (ngưỡng 16 % và 97 %).

### 5.8 EC tự ghi flash của chính nó

Ba đường dưới đây chạy trong firmware gốc, không qua `ifu`. Đã đọc mã 8051 của cả ba. `0xEB38` và `0xDF8C` còn được đối chiếu với kết quả Ghidra; đường lúc khởi động thì không.

| Đường | Kích hoạt | Tác dụng |
|---|---|---|
| Lúc khởi động, `0x0426–0x043F` | byte flash `0x4D` khác 0 (file hãng là `7Fh`) | ghi `00h` tới địa chỉ `40 00 4D` **[V]**, tức file offset 0x4D **[V, dump]**. Chỉ ghi một lần sau mỗi lần nạp: khi byte đã là `00h`, `0x0432` bỏ qua **[V]** |
| Crash dump, `0xEB38` | XDATA `0x9564` khác 0, đặt tại `0xA104` | xóa 20 khối × 0x400 từ `0x1B000` đến hết `0x1FFFF`, rồi ghi dữ liệu tại `0x1B000`, `0x1D000` và header `CRA:` tại `0x1FE00` **[V]**. Có vẻ là nhật ký lỗi của CPU AMD **[I]** |
| Hộp thư, `0xDF8C` | XDATA `0x96F0`, kiểm tra ở mỗi vòng lặp chính (`0xA2DC`) | `DDh` xóa sector tại địa chỉ `0x96F2:0x96F3:0x96F4`. `EEh` đọc flash vào XDATA **[V]** |

> **Cảnh báo:** hộp thư không kiểm tra địa chỉ. Sau reset EC, ba byte địa chỉ bằng 0, nên chỉ cần ghi `DDh` vào `0x96F0` là EC xóa sector chứa vector reset. Ánh xạ sang host `0xD6F0` là **[I]**. Đây là lý do của quy tắc 9.

- Không đặt mã patch vào `0x1B000–0x1FFFF`.
- Điều kiện crash dump tại `0xA0F3–0xA108` **[V]**: XDATA `0x9554` có cả bit 1 và bit 2, và `0x956C` bằng 0. Sau đó `0xEB38` chạy theo máy trạng thái ở `0x9564`, bắt đầu từ `1` (xóa vùng). Nơi nào đặt hai bit của `0x9554`: **[U]**. Manh mối: hai đoạn mã mà `check` chưa duyệt tới là `0xE418–0xE494` (ghi `0x9550`, `0x9552`, `0x9553`, không ghi `0x9554`) và `0x9EFF` (đọc `0x9564`, `0x956C`, `0x956D`) **[V]**.
- Đường ghi byte `0x4D` **[V]**: `0x8C35` đọc byte qua `0x103B–0x103F` với `0x103E = 40h`. `0x8C50` gọi `0x8A8C` (opcode `06`), `0x8B9A` (opcode `02`, địa chỉ từ XDATA `0x0095–0x0097`, dữ liệu từ `0x0A00`), rồi `0x8B23` (opcode `04`). Lệnh này không xóa sector, nên chỉ đổi được bit 1 thành 0.
- Khi so dump với file hãng, xét riêng 0x4D và `0x1B000–0x1FFFF`. Khác biệt ở chỗ khác cần được giải thích trước khi dùng dump.
- Các hàm ghi flash (`0x8162–0x8C34`) được `0xE1ED` chuyển sang RAM để chạy, với địa chỉ nằm cứng trong lệnh gọi. Dời chúng sẽ làm hỏng việc ghi flash **[I]**.

### 5.9 Dump EC từ máy thật **[V, dump]**

Đọc ngày 23/12/2026 bằng `dump_ec.nsh`, hai lần, mỗi lần 131072 byte, cùng SHA-256:

`a2a67cb698a17a9f75ae88e483ecce00488da3b70dc99ffe51cbb78627ec8887`

- **Khác file hãng đúng một byte:** `0x4D`, `7Fh` thành `00h`. Đổi byte này trong bản copy của file hãng thì ra đúng hash trên. EC của máy chạy đúng bản hãng, không bị mod.
- `0x4D = 00h` khớp với đường ghi lúc khởi động ở mục 5.8. Có vẻ EC đã tự ghi byte này ở lần khởi động đầu sau khi nạp **[I]**.
- `0x1B000–0x1FFFF` toàn FFh: không có bản ghi `CRA:`. Có vẻ EC chưa lưu crash dump nào kể từ lần nạp gần nhất **[I]**.
- Dump EC này không chứa serial hay dữ liệu riêng của máy, khác với dump BIOS.
- Hai file được ghi cách nhau 16 giây, gồm cả lúc chờ bấm phím. Một lần đọc tốn không quá 16 giây.

**Cách dùng.** Dump EC máy khác mà ra đúng hash trên thì không cần phân tích lại. Dùng **file hãng** làm gốc để patch và để nạp lại, giữ `7Fh` ở `0x4D`; EC sẽ tự đổi. Sau khi nạp bản mod và khởi động, dump lại chỉ nên lệch với file đã nạp ở `0x4D`, và ở `0x1B000–0x1FFFF` nếu có crash dump.

### 5.10 Bản vá EC tắt quạt khi ngủ (đã nạp trên một máy thật)

Ảnh dựng từ file hãng bằng `build_ec_sleepfan.py`. EC không phụ thuộc bản RAM.

| Bản | Nội dung | SHA-256 | Trạng thái |
|---|---|---|---|
| 1 | tắt quạt ngay khi ngủ, nếu dưới 60 độ | `ffe32b804152411f815d9aeef253a59a29df40d4d0438281ec47353caffac19b` | đã nạp trên máy thật 24/12/2026, quạt tắt khi ngủ ở mức `E` (người dùng xác nhận) |
| 2 | ngủ thì chờ nguội rồi mới tắt quạt, cộng sửa lỗi quạt khi pin yếu | `ddca25105256a79e8b4bcbc2e7ded0032150ab845145a3b51be35c9c339393f0` (tổng 16 bit `0xF205`) | đã nạp trên máy thật 24/12/2026, máy bật lại và vào Windows bình thường (người dùng báo). Quạt chờ nguội khi ngủ và lỗi pin yếu: chưa thử |
| 3 | tắt quạt ngay khi ngủ nếu dưới 60 độ, không chờ nguội, giữ sửa lỗi pin yếu | `38e7d9ebbec1cf63682cde45a015749d0eb671d867ca6e346cd8155cdf76d200` (tổng 16 bit `0xF9FB`) | đã nạp trên máy thật 25/12/2026, máy bật lại bình thường (người dùng báo). Quạt **không** tắt khi ngủ, cả khi máy mát (người dùng báo) |
| 4 | như bản 1 nhưng bỏ hẳn kiểm tra nhiệt độ, EC tự xóa cờ khi máy tắt hoặc khởi động lại, giữ sửa lỗi pin yếu | `becca3d34aeb6bc4ddd629778491495fc8612a15bf9051d6019f83dfe3396810` (tổng 16 bit `0x015E`) | dựng theo yêu cầu người dùng 25/12/2026. Chưa nạp, thay bằng bản 5 |
| 5 | như bản 4, nhưng kiểm tra cờ ngủ **trước** hàm quạt gốc, nên cờ chỉnh tay `0x91C8` không chặn được. Trả lại tốc độ quạt khi thức | `4602c84cc67f1f9ae9f457a03c7c9916d4cdc4be7da74375bc5107a47e9230fa` (tổng 16 bit `0xEFB7`) | đã nạp trên máy thật 25/12/2026. Quạt tắt khi ngủ (người dùng báo). **Ngủ khi FurMark còn chạy: 112 độ lúc thức, sau 173 giây.** Không coi là bản cuối, thay bằng bản 6 |
| 6 | như bản 5, thêm mức cắt khẩn cấp: đang ngủ mà chip từ 90 độ thì quạt chạy hết cỡ tới khi xuống dưới 75 | `de17526efafd9d4ab6113d0cc7e30bfb44a68fba472ba9f181c643de1b1add5e` (tổng 16 bit `0xDFCA`) | **bản đang dùng.** Đã nạp trên máy thật 25/12/2026, máy bật lại bình thường. Ngủ 3 phút: quạt tắt, nhiệt độ không vọt lên (người dùng báo, chưa có số `Last standby`) |

| Offset | Cũ | Mới | Lý do |
|---|---|---|---|
| `0xA2B4` | `02 A5 D4` | `02 FC EE` | bản 5 và 6: tác vụ quạt nhảy vào đoạn mã mới trước, rồi mới tới hàm quạt gốc. Bản 1 đến 4 vá `0xA5DC` (`12 A6 B4` thành `12 FC EE`), nằm sau phép kiểm `0x91C8` |
| `[0xFCEE, 0xFD4D)` | FFh | 95 byte | bản 6: 87 byte xử lý quạt khi ngủ, 8 byte tại `0xFD45` xóa cờ. Bản 5 dùng 57 byte (`HELPER_V5`) và `0xFD27` |
| `0xC464` | `12 FB 7C` | `12 FD 45` | bản 6 (bản 5: `12 FD 27`): xóa cờ rồi mới gọi `0xFB7C` như cũ |
| `0xA019` | `40 02` | `00 00` | bản 2 đến 6: không đổi cấu hình PWM khi pin yếu |

**Lỗi quạt khi pin từ 15 % trở xuống.** Nguồn: [ayaneo-slide-fan-fix](https://github.com/cpmetz/ayaneo-slide-fan-fix), dùng cùng file EC. Đã tự đối chiếu với mã:

- `0x9FFC` gọi `0x9FC2` khi `0x1609` bit 4 = 0 (có vẻ là không cắm sạc **[I]**), `0x00B0` = 1, ACPI mode bật và XDATA `0x050F` ≤ 15. `0xA05B` ghi `0x180B = 0Eh`, `0x180C = 0`, trong khi bảng khởi tạo đặt `0Fh` và `02h`. Không thấy mã nào ghi lại **[V]**.
- Có vẻ đoạn này cho đèn pin yếu ở chân A1 nháy bằng PWM1 (`0x1853–0x1855`), nhưng `0x180B/0x180C` dùng chung với PWM quạt **[I]**. Repo trên báo quạt tắt, hoặc nhảy giữa 0 và 100 %, tới khi reset EC. Chưa tái hiện trên máy của người dùng.
- Bản 2 đến 6 bỏ nhánh này, nên chân A1 xử lý như khi pin trên 15 %. LED ở mục 5.7 không đổi. Chỉ áp dụng hai byte này lên file hãng thì ra đúng hash repo công bố **[V]**.
- Repo cho biết giữ nút nguồn 20 giây khi máy đã tắt sẽ reset EC. Chưa tự xác minh.

- Cờ là EC RAM `0xB0` = `5Ah`, do `UPHK` đặt khi nhận thông báo 7 (vào standby, sau 3 là tắt màn hình) hoặc 5 (vào low power), xóa khi nhận 4 hoặc 8. Thông báo 6 giữ nguyên cờ. Ngày 25/12/2026, loader chỉ đặt cờ ở 5 làm quạt không tắt trên máy thật với EC bản 3 và tay cầm bật (người dùng báo). Có vẻ Windows không gửi 5 khi có thiết bị bận **[I]**, chưa có số đếm để xác nhận. Không thấy `MOV DPTR` nào tới `0x04B0–0x04B8`, DSDT không khai báo các ô này **[V]**. Phần mềm khác có dùng không: **[U]**.
- **Quy tắc bản 5**: cờ bằng `5Ah` thì mỗi lần chạy tác vụ quạt đều đặt `0x1804` = 0, **không xét nhiệt độ hay cờ chỉnh tay `0x91C8`**. Tốc độ cũ lưu ở XDATA `0x04B9` và được ghi lại một lần khi thức, vì hàm gốc không đụng tới PWM ở chế độ chỉnh tay. Nếu ứng dụng còn chạy nặng khi ngủ, chỉ còn cơ chế tự bảo vệ của APU.
- **Quy tắc bản 6** (người dùng đồng ý 25/12/2026): như bản 5, nhưng `0x046B` từ 90 thì đặt `0x1804` = `FFh`, và giữ tới khi dưới 75. Ghi thẳng vào `0x1804`, không gọi hàm gốc, vì hàm gốc thoát ngay khi `0x91C8` = A5h. Trạng thái "đang cắt khẩn cấp" là `0x1804` ≠ 0 và `0x04B9` ≠ 0, không cần ô mới. Lúc bắt đầu ngủ mà chip 75–89 độ thì quạt vẫn tắt ngay: người dùng không muốn chờ nguội, **không tự thêm mức chặn thấp hơn**. Mức 90 và 75 (`HOT`, `COOL`) tự chọn. Cảm biến lỗi trả về 0 thì không có bảo vệ. Tác vụ nhiệt độ chạy dày hơn tác vụ quạt; tác vụ quạt có vẻ khoảng 1 giây một lần **[I]**. Nhánh khẩn cấp mới chỉ kiểm bằng mô phỏng, chưa biết đã từng chạy trên máy thật chưa.
- **EC tự xóa cờ** khi `0x00B0` khác 1, và trong `0xC462`. Hàm này cũng xóa chế độ ACPI (`0x00D0` bit 7), chạy từ `0x0DB1` khi `0x00F5` đi qua 1 → 2 → 3 tại `0x0595–0x05B2` **[V]**, có vẻ là xung reset của host **[I]**. Mục đích: Windows treo khi ngủ thì phiên sau quạt không bị tắt.
- **Phân công (người dùng yêu cầu 25/12/2026):** mọi lỗi quạt sửa trong EC, không vá bằng loader. Loader chỉ báo EC là OS đang ngủ, vì bảng ACPI gốc không báo.
- **Số đo với bản 5 (25/12/2026) [V, người dùng đọc từ màn hình]:** screen off 5, standby 4, low power 5, wake 4, at wake 112, flag at wake 90, highest 112, asleep 173 s. Đường báo ngủ và EC chạy đúng; quạt tắt trong khi GPU vẫn chạy. `highest` chỉ lấy mẫu khi có thông báo, nên đỉnh thật có thể cao hơn. Nguyên nhân ứng dụng còn chạy: `dam` bị tắt (mục 4.9).
- Quy tắc bản 3: tắt khi `0x046B` từ 1 đến 59 và `0x0470` dưới 60, còn lại chạy đường cong gốc.
- **Vì sao bản 3 không tắt quạt: [U].** `Last standby` trên máy thật (EC bản 3, loader đặt cờ ở 7 hoặc 5): flag 0, screen off 10, standby 11, low power 9, wake 11, at wake 40 / 0, highest 56 **[V, người dùng đọc từ màn hình]**. Vậy tín hiệu có tới và nhiệt độ đo được dưới 60. Theo mã, còn ba khả năng: cờ `0x91C8` = A5h do phần mềm như AYASpace đặt; `0x046B` = 0 giữa giấc ngủ; hoặc thông báo 8 xóa cờ sớm. Bản 5 xử lý hai khả năng đầu.
- `Last standby` của loader mới hiện thêm `flag at wake` (90 là đúng, 0 là EC đã xóa cờ giữa chừng) và `asleep` (số giây từ thông báo 7 cuối tới 8, tối đa 255). Nếu `asleep` ngắn hơn nhiều so với thực tế thì 8 đã tới sớm.
- `_DSM` với UUID của Microsoft trả mặt nạ `F9 01`, tức có cả thông báo 4 **[V]**. Chưa biết Windows có gọi 4 trên máy thật không, nên chưa dùng riêng 4 để xóa cờ.
- `0xA683` đọc SMBus `0x98`, lệnh `01h` **[V]**, khớp cảm biến SB-TSI trong APU AMD, tức nhiệt lõi chip **[I]**. Vì vậy mức 60 có thể quá thấp, và cảm biến có thể không trả lời khi chip ngủ sâu **[I]**.
- Bộ nạp mục `C` nhận EC bản 5 và EC gốc; mục `B` nhận bản 6 và bản 5.
- **Quy tắc nhiệt độ bản 2**, xét `0x046B` khi cờ bằng `5Ah`: dưới 45 thì tắt quạt; từ 60 thì chạy đường cong gốc; từ 45 đến 59 thì giữ trạng thái trước. Vì vậy máy nóng lúc bắt đầu ngủ vẫn quay quạt tới khi nguội. Cảm biến trả 0, hoặc `0x0470` từ 60, thì quạt chạy. Mức 45 và 60 tự chọn, không phải số của hãng.
- Loader chỉ đọc `0x04B9`. Không thấy mã EC gốc hay DSDT nào dùng ô này.
- PWM `0x1803` và `0x1807` không đổi. Cờ tắt thì ba hàm quạt cho kết quả giống bản hãng ở mọi mức nhiệt đã mô phỏng **[V, mô phỏng 8051]**.
- Bản 1: khi đang ngủ mà cảm biến lỗi và trả về 0, quạt vẫn tắt. Bản 2 và 3 cho quạt chạy, bản 5 không xét cảm biến, bản 6 để quạt tắt.
- `0xA6B4` giữ nguyên bản hãng, vì ba hàm PWM và `0xA51B` trong đoạn chưa duyệt tới đều gọi nó **[V]**.
- Bảng GPIO tại `0x2B27` đặt chân A2 và A5 ở chế độ chức năng, A1 là output **[V]**. Vì vậy `0x1804` và `0x1807` có vẻ đều ra chân thật, `0x1803` thì không **[I]**.
- **Windows có gọi `UPHK` [V, ảnh chụp máy thật].** Sau một lần thử mức `D`: tắt màn hình 1, standby 2, low power 6, wake 2, cờ về 0. Lúc thức: `0x6B` = 34, `0x70` = 0, RPM = 0.
- **PWM `0x1804` = 0 làm quạt dừng hẳn [V, người dùng xác nhận trên máy thật, 24/12/2026].** Mục `F` đọc lại được `0xD1C8 = A5h` và `0x1804 = 0` qua I2EC, nên ánh xạ host của hai ô này đúng.
- **Rủi ro mất máy:** chưa biết cách cứu EC từ bên ngoài (mục 8). Ngày 24/12/2026, người dùng đã đọc cảnh báo này và yêu cầu thêm mục nạp EC vào USB.
- Bản 1: máy lúc thức hoạt động bình thường sau khi nạp (người dùng báo, 24/12/2026).
- Sau khi nạp: dump lại, chỉ được lệch với file đã nạp ở `0x4D` và `0x1B000–0x1FFFF`.

---

## 6. Tái lập phân tích

### 6.1 Kiểm tra bản gốc và tách bank

Chạy từ thư mục dự án trong cùng shell. Dừng nếu bất kỳ bước nào lỗi. Hai script Python chỉ dùng thư viện chuẩn. `verify_stock.py` kiểm SHA-256 của 17 đường dẫn đã liệt kê, 18 APCB (độ dài, checksum, bản sao, token), dấu hiệu từng bản RAM, UMA và Azalia trong StdDefaults, cặp slot A/B và cặp PEI của từng ROM. File ngoài danh sách không được kiểm tra. Không dùng công cụ này để xác nhận bản mod, dump riêng hay trạng thái máy.

```sh
python3 tools/verify_stock.py
EC=ec/ITE_Eii_00_AS01_A_V02001B.T6.bin
python3 tools/ec8051.py "$EC" check
python3 tools/ec8051.py "$EC" func A5D4
python3 tools/ec8051.py "$EC" xref 91D1
python3 tools/ec8051.py "$EC" calls A5D4
WORK=$(mktemp -d /tmp/as01.XXXXXXXX)
python3 tools/ec8051.py "$EC" split "$WORK/ec"
cp ec/ifu.efi "$WORK/ifu.efi"
for ram in 16G 32G 64G; do
  cp bios/"$ram"/E.AS01* "$WORK/$ram.rom"
done
```

- Chạy `python3 -B tools/test_firmware.py` và `python3 -B -O tools/test_firmware.py` sau khi sửa công cụ, lần lượt từng lệnh: trên macOS hai `acpiexec` chạy cùng lúc dùng chung semaphore và làm hỏng kết quả. Kiểm thử chạy trên dữ liệu trong RAM và file tạm, gồm cả sai hash, sai bản RAM, sai checksum, bản sao lệch, slot lệch, sai bank, bảng ngắt và từ chối ghi đè.
- `check` trên EC gốc cho 1241 điểm vào, 34026 byte mã được duyệt, 56170 byte khác FFh. Khoảng 22,5 KB còn lại là dữ liệu hoặc mã chưa duyệt tới. Đây là kiểm tra bố cục giới hạn. Không kiểm tính đúng của bản patch, checksum EC hay an toàn khi nạp.
- `func` đi theo nhánh trực tiếp, có thể gộp cả hàm được nhảy tới. `calls` tính cả LJMP/AJMP. `calls A5D4` trả về `0:A28A` tại `A2B4`. Cùng lệnh có thể xuất hiện ở nhiều điểm vào. Đối chiếu theo bank và PC. Bank 1 dùng `1:ADDR`.
- `xref` tìm `MOV DPTR,#addr` trong mã đã duyệt, rồi in thêm dòng `unreached bytes` cho chuỗi byte trùng ở nơi khác. Phải xem các dòng này trước khi kết luận "không có tham chiếu". `calls` chỉ liệt kê lệnh gọi và nhảy trực tiếp. Hàm được gọi qua bảng ngắt hoặc bảng con trỏ (0x2A48, 0x2CCB, 0x3664) không hiện caller của đường đó, ví dụ `calls 0117` không in gì. Kết quả rỗng không chứng minh mã chết. Vẫn có thể sót nhảy gián tiếp, địa chỉ tính qua DPL/DPH hoặc `INC DPTR`. Lệnh nạp DPTR chưa chứng minh thao tác đọc hay ghi XDATA.
- `split` tạo hai ảnh phân tích 64 KiB, thay vector reset, thunk và bảng switch, thêm mã giả từ `0x5000`. Không dùng các byte, luồng khởi động hay caller nhân tạo này để patch. Công cụ từ chối ghi đè file có sẵn hoặc dùng vùng đã có dữ liệu cho mã giả.

### 6.2 REA và Ghidra

[REA](https://github.com/morluto/rea) 7.2.0, Node 24.24.0, Ghidra 12.2, JDK 25. Node 22.18.0 bị CLI từ chối. Nếu máy có Node cũ hơn, tải bản 24 từ [nodejs.org/dist](https://nodejs.org/dist/), đối chiếu `SHASUMS256.txt`, rồi thêm thư mục `bin` vào đầu PATH của shell đang dùng. Chạy trong thư mục tạm đã tạo ở trên. Các lệnh chỉ phân tích file.

```sh
(
  set -e
  cd "$WORK"
  export JAVA_HOME=/opt/homebrew/opt/openjdk@25/libexec/openjdk.jdk/Contents/Home
  export GHIDRA_INSTALL_DIR=/opt/homebrew/opt/ghidra/libexec
  export REA_GHIDRA_STARTUP_TIMEOUT_MS=600000
  npx -y rea-agents@7.2.0 doctor --provider ghidra
  for b in 0 1; do
    npx -y rea-agents@7.2.0 decompile-all "$WORK/ec/bank$b.bin" --target-format raw-binary \
      --architecture 8051 --entry-point 0x0 --provider ghidra --output "$WORK/dec$b" --json > "ec$b.json"
  done
  npx -y rea-agents@7.2.0 decompile-all "$WORK/ifu.efi" --provider ghidra --output "$WORK/ifu" --json > ifu.json
  for ram in 16G 32G 64G; do
    npx -y rea-agents@7.2.0 inspect-uefi-firmware "$WORK/$ram.rom" --max-depth 5 --json --full-output > "$ram-map.json"
    npx -y rea-agents@7.2.0 inspect-uefi-nvram "$WORK/$ram.rom" --json --full-output > "$ram-nv.json"
  done
)
```

Đối chiếu SHA-256 trong `subject.identity` của kết quả REA với file đầu vào. Các tiền tố Evidence ID dưới đây ghi nhận lần rà soát này. Lần chạy mới có thể sinh ID khác.

| Nguồn | Evidence ID (tiền tố) | Đã đối chiếu và giới hạn |
|---|---|---|
| EC split 0 / 1 | `ev_0bb6dedf0c1c` / `ev_9f0fe28783b7` | Chạy lại sau khi thêm bảng ngắt. 1538 / 786 file hàm, có mã chung và mã giả. Đối chiếu 0xDF8C, 0x8C35, 0x8C50, 0x2951, 0xE1DC, 0xEB38 với 8051 gốc |
| ifu.efi | `ev_3ba9fdc5b3d0` | Tái dùng decompile đúng SHA-256, xem 0x4CE0, 0x43D0, 0x422C. Chưa chạy tiện ích |
| NVRAM 16G | `ev_6eece4d9e8ed` | StdDefaults, offset và độ dài AmdSetupPHX. GUID đối chiếu IFR |
| UEFI 64G | `ev_afadfce74dc6` | REA báo 16 MiB đầu chưa parse ở lớp flash. Dùng thêm UEFIExtract và byte gốc để kiểm APCB |

### 6.3 BIOS

`iasl` có trong Homebrew `acpica`. Hai công cụ còn lại tải từ GitHub, không nằm trong PATH; kiểm tra SHA-256 của file thực thi rồi thêm vào PATH:

| Công cụ | Nguồn | SHA-256 file thực thi |
|---|---|---|
| UEFIExtract 0.40.0 | [LongSoft/UEFITool](https://github.com/LongSoft/UEFITool/releases/tag/0.40.0), `universal_mac` | `7efee6f2f5656c41aaa84ace6b2d93050849236d9b25af51da89ba5aa133f283` |
| IFRExtractor-RS 1.6.1 | [LongSoft/IFRExtractor-RS](https://github.com/LongSoft/IFRExtractor-RS/releases/tag/v1.6.1), `macos` | `4eb297a09c460ca6c6fb57e5435101994488d285e2a4c15cd2906e47df627ee8` |

**Chỉ dùng bản copy thật.** UEFIExtract ghi kết quả cạnh đầu vào. Không trỏ symlink về thư mục hãng.

```sh
(
  set -e
  cd "$WORK"
  for ram in 16G 32G 64G; do
    UEFIExtract "$ram.rom" all > "$ram.log" 2>&1
    mkdir "$ram"
    for mod in Setup CbsSetupDxePHX AmdPbsSetupDxe AodDxe; do
      src=$(find "$ram.rom.dump" -path "*5C60F367*/* $mod/1 PE32 image section/body.bin")
      cp "$src" "$ram/$mod.efi"
      (cd "$ram" && ifrextractor "$mod.efi" all)
    done
    cp "$(find "$ram.rom.dump" -path "*C118F50D*/0 Raw section/body.bin")" "$ram/DSDT.aml"
    (cd "$ram" && iasl -d DSDT.aml)
  done
)
```

---

## 7. Hướng dẫn theo loại mod

Chưa mục nào được thử trên máy thật. Không suy mức an toàn từ thứ tự bảng. Thao tác lúc chạy vẫn có thể ảnh hưởng nhiệt, sạc hoặc gây ghi lâu dài ở lần boot sau.

| Mục tiêu | Vị trí | Cách làm và rủi ro |
|---|---|---|
| Giới hạn sạc / bypass | XDATA 0x91D1 | Đối chiếu driver, model và phiên bản EC. Xem cả hai điều kiện ở mục 5.6 |
| Quạt tùy chỉnh | XDATA 0x91C8, 0x1804 | Đường ghi từ host theo HandheldCompanion, chưa tự xác minh. Giữ tự động, xem mục 5.5 |
| LED | XDATA 0x9187 và hai nhóm ghi ở mục 5.7 | Không cần flash. Chỉ ghi đúng dải ở quy tắc 9 |
| Dung lượng VRAM | EC RAM 0x9F/0xA0 | BIOS có thể ghi APCB và reset. Danh sách IFR không bảo đảm tương thích từng bản RAM. Reset EC xóa giá trị về 0. Xem mục 4.6 |
| Giới hạn điện, cài đặt CBS | biến `AmdSetupPHX` | Ghi biến UEFI. Backup biến trước. Sai có thể không khởi động được |
| Đường cong quạt mặc định, dòng sạc | EC 0xA5D4, 0xABCB | Patch image EC. Hỏng thì cần cách nạp EC bên ngoài |
| Logo | FFS 0x1000108, mục 4.3 | Giữ cấu trúc FV, FFS, section và BMP. Giải nén lại để kiểm tra |
| Mở menu ẩn | IFR của Setup, dữ liệu AMITSE | Trong DXE FV nén và vùng ký: phá chữ ký capsule |
| Sửa ACPI/DSDT | file `C118F50D` | Dùng loader ở mục 4.9, không cần flash. Sửa trong ROM thì như dòng trên |
| Cấu hình RAM (APCB) | mục 4.2 | Sửa đủ bản sao, tính lại checksum. Rủi ro không khởi động được cao nhất |

### Quy trình patch EC

1. Kiểm tra SHA-256 của file gốc, copy ra nơi khác.
2. Đọc hàm bằng `func`, tìm nơi gọi bằng `calls`, xem xung đột bằng `xref`.
3. Ưu tiên sửa hằng số tại chỗ, giữ nguyên độ dài lệnh. Không dùng `0x1B000–0x1FFFF` (mục 5.8). Trước khi thêm mã phải xác minh vùng FFh không được dùng, đúng bank, đủ chỗ, không cắt lệnh và bảo toàn thanh ghi, cờ, stack. `LJMP` không đổi bank.
4. Kích thước file phải giữ đúng 131072 byte. Không động vào đường nạp lại EC bằng phần mềm, gồm:
   - toàn bộ vùng chung `0x0000–0x4FFF`: header, vector, xử lý ngắt, main, dispatcher, nhận lệnh port 66h, đổi bank, thunk, hàm trợ giúp Keil và bảng `0x3980`;
   - ở bank 0: khối ghi flash `0x800C–0x8C96`, `0xE1ED–0xE285` (chép mã flash sang RAM), và đường vào thứ hai `0xDDBC–0xDECE`, `0xFADA–0xFB37`.

   Mã quạt, sạc và LED ở mục 5.5–5.7 nằm ngoài các vùng này.

   Patch ở chỗ khác vẫn có thể chặn đường này nếu làm treo vòng lặp chính. Khi đó chỉ còn cách nạp ngoài.
5. Chạy `check` và disassemble lại các nhánh bị ảnh hưởng. Với `cmp -l goc.bin mod.bin`, vị trí bắt đầu từ **1**, giá trị byte là **bát phân**. So mọi khác biệt với danh sách offset và byte được phép. Dừng nếu có thay đổi ngoài dự kiến.
6. Xác nhận bản patch vẫn trả lời lệnh `80h`. Nếu không, BIOS có thể treo khi khởi động (mục 4.6).

### Quy trình patch BIOS

1. Chọn đúng ROM theo RAM, kiểm tra hash. Tốt nhất là patch lên dump của chính máy đó, để giữ khóa Windows, fTPM NVRAM và NVRAM. Nếu dùng dump, đọc phần "Dump máy thật" ở mục 4.2 trước.
2. Xác định vùng ký và số bản sao (mục 4.2, 4.3).
3. Patch, tính lại checksum (APCB, FFS, FV) và nén lại nếu cần.
4. Mở lại bằng UEFIExtract, so log, vùng ký, checksum và từng module sau giải nén **với chính ảnh đầu vào**. Nếu có lỗi parse mới, thay đổi ngoài dự kiến hoặc chữ ký đang hợp lệ bị mất hiệu lực, dừng trước khi nạp. Dump máy thật có chữ ký capsule không hợp lệ sẵn (mục 4.3), nên với dump, dòng này không cho biết gì. Checksum đúng không khôi phục chữ ký.
5. Kiểm tra trạng thái PSB trên máy thật trước khi nạp.

---

## 8. Phục hồi

- **BIOS hỏng:** nạp lại dump gốc vào chip SPI 32 MiB bằng programmer ngoài. Cấu trúc slot A/B có thể tự cứu một số lỗi PSP/AGESA **[I]**, nhưng không bao gồm FV chính (mục 4.2). Không trông vào nó.
- **Trước khi nạp BIOS, lưu BitLocker recovery key.** Nạp dump cũ cũng đưa fTPM NVRAM về trạng thái cũ, nên Windows có thể đòi khóa này **[I]**.
- **Đừng nạp nguyên ROM hãng nếu có dump của máy.** Vùng `0x19B0000` của ROM hãng toàn FFh, nên có thể làm mất khóa Windows OEM và dữ liệu fTPM **[I]**.
- **Khôi phục bằng USB của AMI: chưa rõ.** Module PEI `FsRecovery` có tên file `1AZKI.BIN` **[V]**, có vẻ là tên ảnh khôi phục trên USB **[I]**. Cách kích hoạt: **[U]**. Có thể không chạy khi máy treo ở DXE. Không coi là đường cứu.
- **EC hỏng.** Không tìm thấy nguyên ảnh EC 131072 byte hoặc chuỗi `ITE EC-V` trong ba ROM hay 3228 file `body.bin` trên mỗi ROM sau `UEFIExtract all` **[V]**. Phép tìm không loại trừ ảnh khác phiên bản, bị chia nhỏ hoặc chưa giải nén. Không dựa vào flash BIOS để cứu EC. EC có vẻ dùng flash bên trong chip (header của `FEC64.NSH` ghi "eFlash") **[I]**, nên programmer SPI thông thường có thể không cứu được. Cách nạp ngoài cho EC trên board này: **[U]**. Với máy đã dump, file hãng thay được cho dump EC vì chỉ khác byte tự ghi `0x4D` (mục 5.9). Dump EC hay file hãng đều không cứu được EC chết nếu thiếu cách này, vì `ifu` cần EC còn trả lời. Hướng khả dĩ là Arduino Mega với [ecflash](https://github.com/system76/ecflash) **[I]**, còn thiếu mã chip và sơ đồ chân. Lệnh `isp` của nó lưu `backup.rom` rồi **xóa và ghi** nếu khác file đưa vào; phải sửa mã để dừng sau bước lưu nếu chỉ muốn đọc. **Tìm ra cách này trước khi flash EC mod đầu tiên.**

---

## 9. Việc còn mở

- Linux: bỏ `acpi=strict` với nhóm `heartbeat` có hết tự khởi động lại không (mục 4.9).
- 0x133: khởi động khoảng 10 lần bằng loader có `touch_pin_off` với Goodix bật; ai ghi `18043B00` vào chân 32 (mục 4.9).
- Loader mới trên máy thật: Secure Boot, mục `D` cùng menu F7, hai script cài, boot Linux; thứ gì đánh thức CPU khi ngủ (mục 4.9).
- Trạng thái fuse PSB, model và điện áp chip SPI, mã chính xác của chip EC (cần máy thật). Nhánh `/S` của `ifu` in dòng `SPIDeviceID=` (hàm `0x2C74`) **[V]**; chụp màn hình khi dump để có ID này. Đây là ID của flash, chưa chắc suy ra được mã chip EC **[I]**.
- ROM Armor có bật không.
- Menu BIOS nào thực sự hiện trên máy (cần ảnh chụp các tab).
- Quạt, sạc và bàn phím có hoạt động bình thường sau khi dump EC (nhánh `FC`) mà chưa tắt máy không.
- Ai đặt bit 1 và 2 của XDATA `0x9554` để kích hoạt crash dump của EC (manh mối ở mục 5.8).
- Khi nào máy ghi lại APCB và APOB; ý nghĩa nhóm `GNBG` và PSP soft fuse `0xC141`.
- Phần mềm nào ghi EC RAM 0x9F/0xA0. Khởi động lại, tắt máy hoặc ngủ có làm reset EC không.
- Ánh xạ I2EC của host cho cả dải `0x90xx–0x97xx`, và phần mềm nào dùng hộp thư `0x96F0`.
- Giá trị cảm biến khi giao dịch SMBus lỗi, tải của PWM 0x1803 và 0x1807.
- Xác nhận charger BQ24780S và điện trở đo dòng, hành vi bypass khi pin 0%, ý nghĩa APCB token `0xB331378E`.
- Bảng xử lý nút bấm và bàn phím trượt trong EC.
