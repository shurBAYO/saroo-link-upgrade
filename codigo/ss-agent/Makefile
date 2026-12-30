# Los dos trozos que lleva el menu / the two pieces the menu carries. Needs sh-elf binutils.
all: build/agent.bin build/control.bin

build/agent.bin: agent.S agent.ld
	mkdir -p build
	sh-elf-as --big --isa=sh2 -o build/agent.o agent.S
	sh-elf-ld -EB -T agent.ld -o build/agent.elf build/agent.o
	sh-elf-objcopy -O binary build/agent.elf $@

build/control.bin: control.S
	mkdir -p build
	sh-elf-as --big --isa=sh2 -o build/control.o control.S
	sh-elf-ld -EB -Ttext=0x02f20000 -o build/control.elf build/control.o
	sh-elf-objcopy -O binary -j .text build/control.elf $@
