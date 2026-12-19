"""Run linked nor-diag with synthetic OCTOSPI1 registers and flash replies."""
import struct
import unicorn as uc
from unicorn.arm_const import UC_CPU_ARM_CORTEX_M33, UC_ARM_REG_PC, UC_ARM_REG_SP

FLASH = 0x08000000
RAM = 0x20000000
RCC = 0x46020c00
GPIOA = 0x42020000
OSPI = 0x420d1400
OSPIM = 0x420c4000
WORD = struct.Struct('<I')


def run(image, symbols, case):
    cpu = uc.Uc(uc.UC_ARCH_ARM, uc.UC_MODE_THUMB | uc.UC_MODE_MCLASS)
    cpu.ctl_set_cpu_model(UC_CPU_ARM_CORTEX_M33)
    cpu.mem_map(FLASH, (len(image) + 4095) & ~4095, uc.UC_PROT_READ | uc.UC_PROT_EXEC)
    cpu.mem_write(FLASH, image)
    cpu.mem_map(RAM, 0xc0000)
    cpu.mem_write(RAM, b'\xa5' * 0xc0000)
    for base in (0x46020000, GPIOA, 0x420c4000, 0x420d1000, 0xe000e000):
        cpu.mem_map(base, 4096)

    def put(addr, val):
        cpu.mem_write(addr, WORD.pack(val))

    def get(addr):
        return WORD.unpack(cpu.mem_read(addr, 4))[0]

    put(RCC, 0x35)
    put(RCC + 0xf4, 0x0c005000 if case == 'clock' else 0x0c004000)
    put(GPIOA, 0xffffffff)
    id_bytes = {'good': bytes.fromhex('ef4018'), 'missing': b'\xff'*3,
                'wrong': bytes.fromhex('ef4017')}.get(case, b'')
    current_op = 0
    current_index = 0
    writes = []

    def on_write(_cpu, _access, addr, size, value, _user):
        nonlocal current_op, current_index
        writes.append((addr, size, value))
        if addr == OSPI + 0x110:
            current_op, current_index = value, 0
        if addr == OSPI + 0x48 and current_op == 0x03:
            assert value == 0, 'first bytes should be read at address zero'
            current_index = 0
        assert addr != OSPI + 0x50, 'read-only image wrote data register'

    def on_read(_cpu, _access, addr, _size, _value, _user):
        nonlocal current_index
        if addr == OSPI + 0x20:
            put(addr, 0x06)  # FTF and TCF, controller idle.
        if addr == OSPI + 0x50:
            data = id_bytes[current_index] if current_op == 0x9f else current_index
            put(addr, data)
            current_index += 1

    cpu.hook_add(uc.UC_HOOK_MEM_WRITE, on_write, begin=0x42000000, end=0x46ffffff)
    cpu.hook_add(uc.UC_HOOK_MEM_READ, on_read, begin=OSPI, end=OSPI + 0x200)
    sp, reset = struct.unpack_from('<II', image)
    cpu.reg_write(UC_ARM_REG_SP, sp)
    cpu.emu_start(reset, symbols['Idle_Loop'], count=100000)
    assert cpu.reg_read(UC_ARM_REG_PC) == symbols['Idle_Loop'], 'firmware did not park'
    assert cpu.reg_read(UC_ARM_REG_SP) == sp, 'stack imbalance'
    boot = struct.unpack('<III', cpu.mem_read(symbols['g_boot'], 12))
    assert boot == (3, 0, 0x0c000000), boot
    stage, error, jedec = struct.unpack('<III', cpu.mem_read(symbols['g_nor'], 12))
    samples = bytes(cpu.mem_read(symbols['g_nor'] + 12, 16))
    if case == 'clock':
        assert (stage, error, jedec) == (1, 6, 0)
        assert not any(GPIOA <= a < GPIOA + 0x1000 for a, _, _ in writes)
        assert not any(OSPI <= a < OSPI + 0x400 for a, _, _ in writes)
    else:
        expected = {'good': (5, 0, 0x1840ef), 'missing': (3, 2, 0xffffff),
                    'wrong': (3, 3, 0x1740ef)}[case]
        assert (stage, error, jedec) == expected, (case, stage, error, hex(jedec))
        assert get(OSPIM + 4) & 0x10101 == 0x10101, 'OCTOSPIM port 1'
        assert get(OSPI + 8) & (31 << 16) == (23 << 16), 'flash geometry'
        assert get(OSPI + 0x0c) == 3, '1 MHz prescaler'
        assert (GPIOA + 0x18, 4, 1 << 4) in writes, 'NCS was not preloaded high'
        assert (OSPI + 0x110, 4, 0x9f) in writes, 'no JEDEC command'
        if case == 'good':
            assert samples == bytes(range(16)), samples
            assert (OSPI + 0x110, 4, 0x03) in writes, 'no read command'
        else:
            assert samples == bytes(16), 'unexpected read after bad ID'
            assert not any(a == OSPI + 0x110 and v in (0x02, 0x20)
                           for a, _, v in writes), 'flash write command'
    print(f'{case}: stage={stage}, error={error}, jedec={jedec:06x}, sample={samples.hex()}')


def exercise(image, symbols):
    for case in ('good', 'missing', 'wrong', 'clock'):
        run(image, symbols, case)
