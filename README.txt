MyVibeOS - A Teaching RISC-V Macrokernel Operating System
=========================================================

This Vibe OS is implemented with DeepSeek V4, the prompts used to build
it can be found in prompts/, where steps in 6.4.MD costs lots of debugging
during building. The prompts are in Chinese, and can be changed into any
language at ease with AI.

About Token consumption:
937,209,984 tokens in total.

Target Platform: QEMU riscv64 virt machine
Run Mode: OpenSBI + S-mode kernel
Language: C + RISC-V Assembly

Directory Structure:
  kernel/       - Kernel source code
    boot/       - Boot entry and early initialization
    hal/        - Hardware Abstraction Layer (SBI interface)
    mm/         - Memory management (future)
    fs/         - File system (future)
    proc/       - Process management (future)
    dev/        - Device management (future)
  user/         - User space programs (future)
  libs/         - User space libraries (future)
  build/        - Build output
  utils/        - Utility functions (future)
  host-tools/   - Host-side tools (future)

Build & Run:
  make          - Build the kernel
  make run      - Build and run in QEMU
  make cscope   - Generate cscope/ctags index
  make clean    - Clean build artifacts
