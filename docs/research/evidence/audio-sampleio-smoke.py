# Comprobación de auditoría SinteSerrano; no contiene código upstream.
import sys
import runpy
globals().update(runpy.run_path(sys.argv[1]))

x=[math.sin(2*math.pi*440*i/22050) for i in range(22050)]
hz=detect_hz(x,22050)
assert abs(hz-440)<1, hz
hdr,data=user_slot("TEST",[(to_int16(x),69,None,None)])
assert len(hdr)==480 and len(data)==11025
assert struct.unpack_from("<I",hdr,20)[0]==zlib.crc32(data)
print(f"YIN 440Hz -> {hz:.6f}Hz; header={len(hdr)}B data={len(data)}B CRC32=OK")
try:
 user_slot("BIG",[([0]*(SLOT_MAX_DATA*2+2),60,None,None)])
 raise AssertionError("oversize accepted")
except ValueError:
 print("oversize rejected")
print("audio sampleio Python smoke: PASS (not C parity or firmware validation)")

