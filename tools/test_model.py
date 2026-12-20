"""Compile the actual C model for Cortex-M4 and execute its tests in Unicorn."""
import os
from pathlib import Path
import subprocess
import unicorn
from unicorn.arm_const import UC_ARM_REG_SP, UC_ARM_REG_LR, UC_ARM_REG_R0
root=Path(__file__).resolve().parents[1]
tool=Path(os.getenv("PLATFORMIO_CORE_DIR",Path.home()/".platformio"))/"packages/toolchain-gccarmnoneeabi/bin"
suffix=".exe" if os.name=="nt" else ""
build=root/".tools/model-tests";build.mkdir(parents=True,exist_ok=True)
def run(name,*args):
    return subprocess.check_output([str(tool/("arm-none-eabi-"+name+suffix)),*map(str,args)],text=True)
elf=build/"tests.elf"
run("gcc","-mcpu=cortex-m4","-mthumb","-Os","-nostartfiles","--specs=nosys.specs",
    "-Wl,-Ttext=0x10000","-Wl,-e,run_tests","-I",root/"firmware/include",
    root/"firmware/src/model.c",root/"tests/model_test.c","-o",elf)
run("objcopy","-O","binary",elf,build/"tests.bin")
symbols=run("nm",elf)
entry=int(next(line.split()[0] for line in symbols.splitlines() if line.endswith(" run_tests")),16)
cpu=unicorn.Uc(unicorn.UC_ARCH_ARM,unicorn.UC_MODE_THUMB)
cpu.mem_map(0x10000,0x100000);cpu.mem_write(0x10000,(build/"tests.bin").read_bytes())
cpu.mem_map(0x20000000,0x20000);cpu.reg_write(UC_ARM_REG_SP,0x20010000)
cpu.reg_write(UC_ARM_REG_LR,0x90001)
cpu.emu_start(entry|1,0x90000,count=1000000)
result=cpu.reg_read(UC_ARM_REG_R0)
if result: raise SystemExit(f"C test failed at line {result}")
print("Cortex-M4 model tests PASS: sensor decoding, strict commands, truncation, expiry and rollover")
