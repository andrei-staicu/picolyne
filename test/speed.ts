// Runs a Python file in MicroPython on the simulated board, to compare it with PicoLyne on the same one.
//   speed.sh FIRMWARE.uf2 FILE.py      (see there)
import { RP2350 } from '@EMU@/index';
import { USBCDC } from '@EMU@/usb/cdc';
import { ConsoleLogger, LogLevel } from '@EMU@/utils/logging';
import fs from 'fs';
const mcu: any = new RP2350({ coreArch: 'arm' } as any); mcu.logger = new ConsoleLogger(LogLevel.Error);
mcu.loadFirmware(process.argv[2], { initChip: false }); mcu.reset();
// MicroPython waits until the select line of the flash is high again; the simulated board never shows that it is.
const read = mcu.readUint32.bind(mcu); mcu.readUint32 = (a: number) => (a >>> 0) === 0x40030018 ? read(a) | 1 << 9 : read(a);
const cdc = new USBCDC(mcu.usbCtrl), dec = new TextDecoder(), q: number[] = []; let out = '', step = 0; const t0 = Date.now();
cdc.onDeviceConnected = () => { q.push(13); };
cdc.onSerialData = (v: Uint8Array, n: number) => { out += dec.decode(v.subarray(0, n)); };
function batch() {
  for (let k = 0; k < 40; k++) { for (let i = 0; i < 20000; i++) mcu.step(); if (q.length) cdc.sendSerialByte(q.shift()!); }
  if (step === 0 && out.endsWith('>>> ')) { step = 1; out = ''; q.push(5); for (const c of fs.readFileSync(process.argv[3], 'latin1')) q.push(c === '\n' ? 13 : c.charCodeAt(0)); q.push(4); }	// paste mode, and its end
  else if (step === 1 && !q.length && out.includes('\r\n>>> ')) { const a = out.split(/=== /).pop()!; console.log(a.split('\r\n').filter((l) => !l.startsWith('>>>') && l).join('\n')); process.exit(0); }
  if (Date.now() - t0 > +(process.env.MAX || 300) * 1000) { console.log('time limit; so far:\n' + out.slice(-2000)); process.exit(1); }
  setImmediate(batch);
}
batch();
