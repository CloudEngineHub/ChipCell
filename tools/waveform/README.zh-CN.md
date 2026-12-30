# 重新生成 ChipCell 波形表

[English](README.md) · **简体中文** · [ChipCell 首页](../../README.zh-CN.md)

运行 [generate.sh](generate.sh) 可重新生成 [main/waveform](../../main/waveform/) 下的全部 12 个头文件，并与仓库版本逐字节比对。脚本把结果写入新目录，保留原固件文件。常规 ESP-IDF 编译直接使用仓库内的表，无需执行本步骤。

工具针对现有 B41 配置离线计算，采用 PCI 42、25 PRB、TDD 配置 1、特殊子帧配置 0。无需开发板、手机、SIM 卡密钥或射频设备。

## 在 ChipCell 根目录运行

建议使用支持 AVX 的 Ubuntu 24.04 x86-64 主机和 Bash。首次运行会下载[指定版本的 srsRAN 4G](https://github.com/srsran/srsRAN_4G/tree/6bcbd9e5bf8686aa7085202cd847c5ddd64a9c16) 并编译主机库。请在虚拟环境中使用 Python 3.10–3.12。

```bash
sudo apt update
sudo apt install git build-essential ninja-build cmake pkg-config libfftw3-dev \
    libmbedtls-dev libboost-program-options-dev libsctp-dev libconfig++-dev python3-venv
python3 -m venv build-waveform/venv
source build-waveform/venv/bin/activate
python -m pip install numpy==1.26.4 scipy==1.13.1
./tools/waveform/generate.sh
```

默认使用 4 个编译任务，在命令前加 `JOBS=8` 可以调整并行度。如果本地已有指定提交且无修改的 srsRAN Git 仓库，安装依赖后可离线运行。不同源码目录请使用独立的构建目录。

```bash
./tools/waveform/generate.sh /path/to/srsRAN_4G /tmp/chipcell-build
```

## 怎样判断是否复现

脚本先打印构建目录下的 `run.XXXXXXXX/headers/` 实际路径，每个一致的文件显示一行 `MATCH`。只有看到 **`12/12 headers byte-identical`** 且退出码为零才算通过。有差异时会打印第一个不同的字节和行号，保留两份文件供检查。脚本只在最后比对时读取仓库内的波形表。

实测环境为 Ubuntu 24.04 x86-64、GCC 13.3、Python 3.10.19 和 FFTW 3.3.10。不同机器上的 FFTW 可能采用不同的计算顺序，接近舍入边界的微小浮点误差就能改变 IQ 采样值或摘要。[broadcast.wisdom](broadcast.wisdom) 和 [control.wisdom](control.wisdom) 分别记录广播采样和控制信号定标所用的两套 FFTW 计算计划。脚本使用独立缓存。如果本机 FFTW 无法使用这两套计划，请优先对齐实测环境。比对不设误差容限，也不会自动替换文件。

## 各张表的生成过程

| 头文件 | 主机侧计算 |
| --- | --- |
| `dl.h` | [si.cc](si.cc) 编码 SIB1/2。[reference.c](reference.c) 和 [bcch.h](bcch.h) 生成 80 ms 的 TDD 时序和 1,024 种 PBCH 波形。[broadcast.py](broadcast.py) 将 7.68 Msps 重采样至 16 Msps，按每页 128 点去重打包。 |
| `bank_digest.h` | [digest.c](digest.c) 使用**新生成的** `dl.h` 与[固件播放代码](../../main/replay.c)，计算零频偏补偿下 16 个半帧的摘要。 |
| `rar_sf9.h`、`setup_sf4.h`、`complete_sf.h`、`dcch_sf4.h`、`drb_sf4.h` | [setup.cc](setup.cc) 按 `dsr-TransMax = n64` 编码 RRCConnectionSetup。[grids.c](grids.c) 生成控制与数据资源网格，[tables.py](tables.py) 打包基准 QPSK 符号的正负号，以及逐位翻转得到的异或差分。 |
| `sr_sf7.h`、`ack_sf8.h` | 用合成的 PUCCH 调度请求和 ACK 采样生成相关模板，SR 表还包含一组 DCI 0 授权。 |
| `msg3_sf7.h`、`rv_sf7.h`、`data_sf7.h` | 生成上行导频与授权采样，并计算 80 和 232 比特 Turbo 码块的扰码、交织和冗余版本映射。 |

改变小区或授权配置需要同步修改生成器和固件。这里的比对只覆盖已发布配置。主机工具与固件的许可见[源码与第三方来源](../../NOTICE.zh-CN.md)。
