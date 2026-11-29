#!/usr/bin/env python
# Python 1.5-compatible IBM OS/2 PPC MetaWare ELF post-link transform.
# Usage: python POST15B.PY DD_DEC.DYN DECBOOT.DYN
# Source logic: POSTLNK2.PY from TULIP65.ZIP.
# Input is never modified. Requires verified 3-LOAD MetaWare layout.
import os
import sys
import string

OBJECTS = ('_mk_task_self_', '_mk_portspace_self_',
    '_mk_host_self_', '_mk_vmspace_self_', 'io_control_port',
    'dma_control_port', 'host_control_port', '_cthread_exit_routine',
    'environ', 'cthread_stack_size', 'libc_init_routine',
    'PN_ThreadBeginLock', 'PN_ArrayIndex', 'PN_ThreadBeginArray')

def require(ok, msg):
    if not ok:
        raise ValueError(msg)

def bounds(b, o, n):
    return o >= 0 and n >= 0 and o+n <= len(b)

def r16(b, o):
    require(bounds(b, o, 2), 'u16 out of bounds')
    return b[o] + (b[o+1] << 8)

def r32(b, o):
    require(bounds(b, o, 4), 'u32 out of bounds')
    v = long(b[o]) + (long(b[o+1]) << 8) + (long(b[o+2]) << 16) + (long(b[o+3]) << 24)
    if v <= 2147483647:
        return int(v)
    return v

def w16(b, o, v):
    b[o] = int(v & 255)
    b[o+1] = int((v >> 8) & 255)

def w32(b, o, v):
    w16(b, o, v & 65535)
    w16(b, o+2, (v >> 16) & 65535)

def as_string(b):
    return string.join(map(chr, b), '')

def transform(raw):
    b = map(ord, raw)
    print 'Input size: %d bytes' % len(b)
    print 'Header bytes:',
    for v in b[:20]:
        print '%02X' % v,
    print
    require(len(b) >= 52, 'ELF header too short')
    require(b[:4] == [127, 69, 76, 70], 'Invalid ELF magic')
    require(b[4] == 1, 'Not ELF32')
    require(b[5] == 1, 'Not little-endian ELF')
    require(b[6] == 1, 'Invalid ELF version')
    print 'ELF type: %d, machine: %d' % (r16(b, 16), r16(b, 18))
    require(r16(b, 16) == 2, 'Not ET_EXEC')
    require(r16(b, 18) == 20, 'Not PowerPC')
    phoff, phent, phnum = r32(b, 28), r16(b, 42), r16(b, 44)
    require(phent == 32 and 0 < phnum <= 128 and bounds(b, phoff, phent*phnum), 'invalid PHDR table')
    loads = []
    osheads = []
    for i in range(phnum):
        p = phoff+i*phent
        if r32(b, p) == 1:
            loads.append(p)
        if r32(b, p) == 0x60000001:
            osheads.append(p)
    require(len(loads) == 3, 'expected exactly three PT_LOAD entries')
    require(len(osheads) == 1, 'expected one MetaWare OS-specific program header')
    a, c, d = loads
    require(r32(b, a+24) == 5 and r32(b, c+24) == 5 and (r32(b, d+24) & 2), 'unexpected LOAD permissions')
    aoff, coff = r32(b, a+4), r32(b, c+4)
    av, cv = r32(b, a+8), r32(b, c+8)
    amem, cmem = r32(b, a+20), r32(b, c+20)
    afile, cfile = r32(b, a+16), r32(b, c+16)
    require(coff >= aoff and cv >= av and coff-aoff == cv-av, 'incompatible LOAD virtual/file offsets')
    gap = (cv-av)-amem
    require(0 <= gap <= 16, 'unsupported LOAD memory gap')
    require(afile <= amem, 'invalid first LOAD file size')
    require(bounds(b, aoff, afile) and bounds(b, coff, cfile), 'LOAD outside file')
    missing = coff-(aoff+afile)
    require(bounds(b, aoff+afile, missing) and b[aoff+afile:coff].count(0) == missing,
            'PLT/alignment area is not zero-filled')
    merged = coff+cfile-aoff
    require(merged == cv+cmem-av and bounds(b, aoff, merged), 'merged LOAD spans do not match')
    os_off = r32(b, osheads[0]+4)
    require(bounds(b, os_off, 4) and r32(b, os_off) == 4, 'unsupported OS-specific metadata')
    shoff, shent, shnum, shstridx = r32(b, 32), r16(b, 46), r16(b, 48), r16(b, 50)
    require(shent == 40 and 0 < shnum <= 512 and bounds(b, shoff, shent*shnum) and shstridx < shnum,
            'invalid section header table')
    h = shoff+shstridx*shent
    so, ss = r32(b, h+16), r32(b, h+20)
    require(bounds(b, so, ss), 'section string table outside ELF')
    section_names = as_string(b[so:so+ss])
    sections = {}
    for i in range(shnum):
        h = shoff+i*shent
        no = r32(b, h)
        require(no < len(section_names), 'invalid section name offset')
        name = string.split(section_names[no:], '\0', 1)[0]
        sections[name] = (r32(b, h+16), r32(b, h+20), r32(b, h+36))
    for name in ('.dynsym', '.dynstr', '.dynamic'):
        require(sections.has_key(name), 'missing '+name)
    sy, sysz, syent = sections['.dynsym']
    st, stsz, unused = sections['.dynstr']
    dt, dtsz, dtent = sections['.dynamic']
    require(syent == 16 and dtent == 8 and sysz%16 == 0 and dtsz%8 == 0, 'unexpected ELF record sizes')
    require(bounds(b, sy, sysz) and bounds(b, st, stsz) and bounds(b, dt, dtsz), 'ELF tables outside file')
    strings = as_string(b[st:st+stsz])
    num = sysz/16-1
    require(num >= 20, 'unexpectedly few imported symbols')
    imported = []
    for i in range(1, num+1):
        o = sy+16*i
        no = r32(b, o)
        require(no < len(strings) and string.find(strings[no:], '\0') >= 0, 'bad dynamic symbol name')
        name = string.split(strings[no:], '\0', 1)[0]
        require(b[o+12] == 0x1b and r16(b, o+14) == 2, 'unexpected imported symbol '+name)
        imported.append((o, name))
    dynamic = []
    for i in range(dtsz/8):
        tag = r32(b, dt+8*i)
        val = r32(b, dt+8*i+4)
        if tag and not (0x60000004 <= tag <= 0x60000006):
            dynamic.append((tag, val))
    require(len(dynamic) < dtsz/8, 'dynamic tag table cannot be terminated')
    # All safety validations complete; apply exact POSTLNK2 transformations.
    w32(b, os_off, 1)
    for o,name in imported:
        isobj = name in OBJECTS
        w32(b, o+4, 0)
        if isobj:
            w32(b, o+8, 4)
            b[o+12] = 0x11
        else:
            w32(b, o+8, 0)
            b[o+12] = 0x12
        w16(b, o+14, 0)
    for i in range(dtsz/8):
        if i < len(dynamic):
            t,v = dynamic[i]
        else:
            t,v = 0,0
        w32(b, dt+8*i, t)
        w32(b, dt+8*i+4, v)
    w32(b, a+16, merged)
    w32(b, a+20, merged)
    w32(b, a+24, 7)
    w32(b, c, 0)
    return as_string(b)

def canonical(path):
    if not os.path.isabs(path):
        path = os.path.join(os.getcwd(), path)
    return string.lower(os.path.normcase(os.path.normpath(path)))

def main():
    if len(sys.argv) != 3:
        sys.exit('Usage: python POST15B.PY DD_DEC.DYN DECBOOT.DYN')
    inp, out = sys.argv[1], sys.argv[2]
    if canonical(inp) == canonical(out):
        sys.exit('Input and output must be different files')
    try:
        f = open(inp, 'rb')
        try:
            raw = f.read()
        finally:
            f.close()
        result = transform(raw)
        f = open(out, 'wb')
        try:
            f.write(result)
        finally:
            f.close()
        print 'Wrote %s (%d bytes)' % (out, len(result))
    except (ValueError, IOError), exc:
        sys.exit('Error: '+str(exc))

if __name__ == '__main__':
    main()
