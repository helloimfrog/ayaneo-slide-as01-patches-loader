# AYANEO Slide: các bản sửa lỗi firmware

[English](README.md) · **Tiếng Việt**

Các bản sửa lỗi không chính thức cho AYANEO Slide (bo mạch `AS01`), không đụng vào chip BIOS.

## Mục lục

1. [Vì sao có repo này](#why)
2. [Repo này sửa những gì](#fixes)
3. [Cách hoạt động](#how)
4. [Cài đặt](#install)
   - [Trước khi bắt đầu](#before)
   - [Bước 1: Tắt Secure Boot và các thiết lập BIOS cần thiết](#secure-boot-off)
   - [Bước 2: Build loader](#build)
   - [Bước 3: Cài loader](#loader)
   - [Bước 4: Flash Modded EC](#ec)
   - [Tùy chọn: Bật lại Secure Boot](#secure-boot-on)
5. [Câu hỏi thường gặp](#faq)
6. [Gỡ cài đặt](#uninstall)
7. [Dành cho người phát triển](#dev)

<a id="why"></a>

## 1. Vì sao có repo này

AYANEO Slide có phần cứng tốt nhưng bị firmware kìm lại. Máy không báo sạc pin dù pin vẫn đang được sạc, quạt vẫn quay khi máy ngủ, Windows thỉnh thoảng bị màn hình xanh, còn Linux có khi ngủ rồi không dậy nữa.

Bản BIOS mới nhất là từ tháng 6/2024 và vẫn còn các lỗi này. Repo này ra đời để sửa chúng.

Dành cho BIOS `20240606` và EC `0.1B.1`. Đã thử trên một máy bản 32 GB.

<a id="fixes"></a>

## 2. Repo này sửa những gì

| # | Lỗi | Gặp trên | Sửa bằng | Tình trạng |
|---|---|---|---|---|
| [01](patches/01-ac-status/README.md) | Không báo sạc pin dù trên thực tế pin vẫn đang được sạc | Windows | Loader | Đã hoạt động |
| [02](patches/02-touch-bluescreen/README.md) | Lỗi màn hình xanh (`0x133`) khi khởi động vào Windows | Windows | Loader | Cần thử thêm |
| [03](patches/03-power-button/README.md) | Nút nguồn không đánh thức được máy | Windows | Loader | Đã hoạt động |
| [04](patches/04-sleep-fan/README.md) | Quạt vẫn quay khi máy ngủ | Windows, Linux | Loader + Modded EC | Đã hoạt động |
| [05](patches/05-low-battery-fan/README.md) | Quạt chạy sai sau khi pin xuống từ 15 % trở xuống | Mọi hệ điều hành | Modded EC | Đang dùng, chưa kiểm chứng |
| [06](patches/06-linux-heartbeat/README.md) | Linux tự khởi động lại bất chợt | Linux | Loader | Đến nay chưa thấy bị lại |
| [07](patches/07-linux-wake-hang/README.md) | Linux thức dậy với màn hình đen | Linux | Loader | Đã hoạt động |
| [08](patches/08-brightness/README.md) | Độ sáng thấp nhất và cao nhất trông gần như nhau | Windows, Linux | Loader | Đã thử trên máy của chúng tôi |
| [09](patches/09-sleep-lights/README.md) | Đèn quanh cần analog vẫn sáng khi máy ngủ | Windows | Loader + Modded EC | Chưa thử |

> **Các sửa chữa này áp dụng cho tất cả hệ điều hành đang cài trong máy, cả Windows lẫn Linux**, miễn là bạn mở chúng qua loader.

<a id="how"></a>

## 3. Cách hoạt động

Phần lớn các lỗi trên đến từ hai nơi:

- **Bảng ACPI**: bản mô tả phần cứng mà BIOS đưa cho hệ điều hành. Một số mục trong đó bị sai hoặc bị thiếu.
- **EC**: con chip nhỏ lo việc điều khiển quạt, sạc pin và nút nguồn.

Sửa thẳng vào BIOS thì rủi ro, nên chúng tôi để nguyên BIOS và sửa lại những chỗ sai của nó mỗi lần khởi động:

```
Bật máy → BIOS → Frog's OS Loader → Windows hoặc Linux
                       │
                       └─ sửa các bảng ACPI trong bộ nhớ
```

- **Loader** là một menu khởi động nhỏ. Bạn chọn hệ điều hành, nó sửa các bảng ACPI trong bộ nhớ rồi mở hệ điều hành đó. Không có gì được ghi vào BIOS.
- **Các patch** nằm trong [`patches/`](patches), mỗi lỗi một thư mục. Patch nào không khớp với máy của bạn thì loader bỏ qua.
- **Modded EC** là bản EC gốc với vài chỉnh sửa nhỏ cho quạt. Đây là thay đổi vĩnh viễn duy nhất.

<a id="install"></a>

## 4. Cài đặt

<a id="before"></a>

### Trước khi bắt đầu

- **Lưu khóa khôi phục BitLocker sang một thiết bị khác.** Windows có thể hỏi khóa này về sau. Để xem khóa, chạy lệnh sau trong Command Prompt với quyền administrator:

  ```bat
  manage-bde -protectors -get C:
  ```

- Sao lưu dữ liệu quan trọng.
- Chuẩn bị một USB trống.

Bạn tự chịu rủi ro khi sử dụng.

<a id="secure-boot-off"></a>

### Bước 1: Tắt Secure Boot và các thiết lập BIOS cần thiết

> **Phải đặt mật khẩu admin trong BIOS thì máy mới cho thay đổi Secure Boot.** Hãy ghi lại mật khẩu này.

1. Bật máy và giữ **Esc** hoặc **Del** để vào BIOS.
2. Mở `Security` và đặt `Administrator Password`. Để trống `User Password`.
3. Mở `Security` > `Secure Boot` và đổi `Secure Boot` thành `Disabled`.
4. Mở `Advanced` > `AMD PBS` và đổi `S3/Modern Standby Support` thành `Modern Standby Enable`, rồi đổi `Modern Standby Type` thành `Modern Standby + S0i2 + S0i3`. Bản sửa 03, 04 và 09 cần Modern Standby.
5. Lưu và thoát.

<a id="build"></a>

### Bước 2: Build loader

Build trên macOS hoặc Linux. Cài các công cụ cần thiết:

```sh
# macOS
brew install acpica lld

# Debian hoặc Ubuntu
sudo apt install acpica-tools clang lld python3 xxd curl unzip
```

Tải repo này về, mở terminal trong thư mục của nó rồi chạy:

```sh
sh loader/build.sh
```

Chép **toàn bộ nội dung bên trong** `loader/out/usb` vào thư mục gốc của một USB định dạng **FAT32 (MBR)**.

**Nên chạy thử trước:** cắm USB vào Slide, bấm **F7** khi bật máy và chọn USB. Loader sẽ chạy mà chưa cần cài.

<a id="loader"></a>

### Bước 3: Cài loader

Chỉ chạy **một** trình cài đặt, từ hệ điều hành nào cũng được. Loader tự tìm các hệ điều hành còn lại.

**Windows:** bấm chuột phải vào `install_windows.bat` trên USB, chọn **Run as administrator**, rồi bấm Enter. Sau đó tắt Fast Startup trong Control Panel > Power Options > Choose what the power buttons do.

**Linux:** cài `efibootmgr`, thêm `sbctl` hoặc `sbsigntool` nếu sau này muốn bật lại Secure Boot. Sau đó mở terminal trong USB và chạy:

```sh
sudo sh install_linux.sh
```

Khi thấy chữ `INSTALLED`, rút USB và khởi động lại. Từ giờ loader sẽ mở đầu tiên. Các mục khởi động cũ vẫn còn trong menu **F7**.

Khi cần cập nhật, build lại rồi chạy lại **đúng** trình cài đặt đã dùng.

<a id="ec"></a>

### Bước 4: Flash Modded EC

> [!CAUTION]
> **Nếu bước này thất bại, máy có thể không bao giờ bật lên được nữa, và chúng tôi chưa biết cách nào để cứu.** Bạn có thể bỏ qua bước này: chỉ mất bản sửa 04, 05 và 09.

**Trên Windows, hãy kiểm tra [DAM](#dam) trước.** Nếu DAM bị tắt, các tác vụ có thể vẫn chạy khi máy ngủ trong lúc quạt không quay, khiến máy nóng lên và có thể gây hại cho phần cứng.

Bạn cần:

- Secure Boot đang tắt
- đang cắm sạc và pin từ 50 % trở lên
- EC gốc, phiên bản `0.1B.1`

Sau đó:

1. Trong loader, bấm **Tab** và chọn **C. Flash Modded EC**.
2. Đọc cảnh báo, rồi gõ `FLASH`.
3. Máy sẽ so EC hiện tại với bản gốc. Nếu khác, nó dừng lại và không ghi gì.
4. Khi thấy `LAST CHANCE`, bấm **q** để dừng, hoặc phím bất kỳ khác để ghi.
5. **Không chạm vào nút nguồn hay dây sạc** trong lúc đang ghi. Khi flash thành công, máy sẽ tự tắt.
6. Đợi vài giây, sau đó giữ nút nguồn để bật máy trở lại.

Nếu thấy báo lỗi, hãy chụp màn hình và tìm người hỗ trợ trước khi làm bất cứ điều gì khác.

Sau khi flash thành công, tiêu đề của loader sẽ ghi `(Modded EC)`.

<a id="secure-boot-on"></a>

### Tùy chọn: Bật lại Secure Boot

Hãy làm việc này sau khi đã flash EC, vì công cụ flash không chạy được khi Secure Boot đang bật.

1. Vào BIOS (trong loader: bấm **Tab**, rồi **E**).
2. Mở `Security` > `Secure Boot`, đổi `Secure Boot Mode` thành `Custom`, rồi mở `Key Management`.
3. Chọn `Authorized Signatures (db)` > `Append`.
4. Khi được hỏi về khóa mặc định của nhà sản xuất, chọn **No**.
5. Trên **ổ cứng trong máy**, không phải USB, chọn `EFI` > `AS01` > `AS01.cer`, rồi chọn `Public Key Certificate`.
6. Lưu và thoát, rồi kiểm tra loader vẫn chạy.
7. Vào lại BIOS, đổi `Secure Boot` thành `Enabled`, rồi lưu và thoát.

Nếu loader không chạy nữa, hãy tắt lại Secure Boot.

> [!WARNING]
> Trong `Key Management`, chỉ dùng `Append`. Không bao giờ chọn `Update`, `Delete`, `Restore Factory Keys` hay `Reset To Setup Mode`: chúng có thể xóa những khóa mà hệ điều hành của bạn cần.

<a id="faq"></a>

## 5. Câu hỏi thường gặp

<a id="dam"></a>

### Windows: máy nóng khi ngủ, hoặc game vẫn chạy

Hãy kiểm tra **DAM** (Desktop Activity Moderator), thành phần của Windows có nhiệm vụ đóng băng ứng dụng khi máy ngủ. Nếu nó bị tắt, ứng dụng vẫn chạy trong khi quạt không quay. Máy của chúng tôi từng lên tới 112 °C vì lý do này.

Mở Command Prompt với quyền administrator:

```bat
sc qc dam
```

Nếu `START_TYPE` là `DISABLED`, chạy lệnh sau rồi khởi động lại:

```bat
sc config dam start= system
```

### Windows hỏi khóa khôi phục BitLocker

Đây là điều bình thường sau khi đổi Secure Boot hoặc thêm loader. Hãy nhập khóa bạn đã lưu.

### Loader tự mở một hệ điều hành

Sau 5 giây, loader mở hệ điều hành bạn chọn lần trước. Bấm phím bất kỳ để dừng lại.

### Các bản sửa có vẻ không có tác dụng

Kiểm tra xem loader có hiện ra khi bật máy không. Nếu không, bấm F7, chọn `Frog's OS Loader`, rồi chạy lại trình cài đặt.

### `INVALID SIGNATURE, refused by Secure Boot`

Trong loader, chọn **D. Fix Invalid Signature** rồi bấm **Y**, nhưng chỉ với hệ điều hành do chính bạn cài. Có thể bạn phải làm lại sau khi hệ điều hành đó cập nhật.

Nếu gặp `bad shim signature` hoặc `prohibited by secure boot policy` trên Linux, hãy ký kernel hoặc thêm khóa của nó bằng MOK.

### Loader từ chối flash EC

| Thông báo | Cách xử lý |
|---|---|
| `plug in the charger` | Cắm sạc |
| `charge the battery to 50 % or more` | Sạc thêm pin |
| `the fan is not in automatic mode` | Đưa quạt về chế độ tự động trong ứng dụng chỉnh quạt |
| `EC does not answer as version 0.1B.1` | EC của bạn là phiên bản khác, không được hỗ trợ |
| `another drive has a different \EFI\AS01\ecflash, remove it` | Rút USB |
| `EC flash tools are not signed on purpose` | Tắt Secure Boot |
| `the EC does not hold the original image` | EC đã được chỉnh sửa, hoặc là bản khác |

Dòng `mm: Invalid data width` là bình thường.

Đừng bao giờ khởi động từ USB làm bằng thư mục `vendor/ec` chỉ để xem thử: nó sẽ flash EC mà không hỏi.

### Màn hình xanh `0x133` quay lại

Kiểm tra xem bạn có mở Windows qua loader không. Nếu có, hãy báo lại kèm file trong `C:\Windows\Minidump`.

### Pin vẫn tụt khi Windows ngủ

Đây là điều bình thường: ngủ không phải là tắt máy hoàn toàn, nên pin vẫn tụt một ít. Nếu nghỉ lâu, hãy dùng Hibernate.

### Linux vẫn thức dậy với màn hình đen

Chạy `grep GP18 /proc/acpi/wakeup`. Nếu không in ra gì, Linux đã không được mở qua loader.

### Tay cầm liên tục ngắt kết nối trên Linux

Đây là lỗi đã biết và chưa sửa được.

### Màn hình nhấp nháy ở độ sáng thấp nhất

Hãy tăng độ sáng lên một chút và báo lại cho chúng tôi.

<a id="uninstall"></a>

## 6. Gỡ cài đặt

1. Nếu bạn từng dùng **D. Fix Invalid Signature**, hãy mở lại mục đó và bấm **X**.
2. Gỡ loader:
   - **Windows:** chạy `install_windows.bat` với quyền administrator và gõ `remove`.
   - **Linux:** `sudo sh install_linux.sh remove`

Bạn có thể giữ lại Modded EC. Nếu muốn quay về bản gốc, dùng **B. Flash Original EC** *trước khi* gỡ loader. Việc này có cùng rủi ro như bước 4.

<a id="dev"></a>

## 7. Dành cho người phát triển

Hãy đọc [AGENTS.md](AGENTS.md) trước khi thay đổi bất cứ thứ gì. Toàn bộ phần phân tích nằm trong [`docs/`](docs).
