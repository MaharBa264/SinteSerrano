// Comprobación de auditoría SinteSerrano; no contiene código upstream.
import { readFileSync } from "node:fs";
const src = readFileSync(process.argv[2], "utf8");

const m = await import("data:text/javascript," + encodeURIComponent(src));
const assert=(x,msg)=>{if(!x)throw Error(msg)};
assert(m.crc32(new TextEncoder().encode("123456789"))===0xcbf43926,"CRC32");
for(const n of [512,7424,7425,22050]){
 const x=Int16Array.from({length:n},(_,i)=>Math.round(20000*Math.sin(2*Math.PI*440*i/22050)));
 const p=m.encode(x), d=m.decode(p,n);
 assert(p.length===m.sectorsFor(n)*3828,"payload length");assert(d.length===n,"decoded length");
 const w=m.parseWav(m.wav16(d,22050));assert(w.rate===22050&&w.channels[0].length===n,"WAV");
 console.log("frames="+n+" sectors="+m.sectorsFor(n)+" payload="+p.length+" SNR="+m.snr(x,p).toFixed(2)+"dB");
}
console.log("audio codec JS smoke: PASS (not C parity or firmware validation)");

