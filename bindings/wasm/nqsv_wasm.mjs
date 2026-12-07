import { readFileSync } from 'node:fs'
export async function loadNqsvWasm(path) {
  const memory = new WebAssembly.Memory({ initial: 4 })
  const { instance } = await WebAssembly.instantiate(readFileSync(path), { env: { memory } })
  const mem = instance.exports.memory || memory
  return {
    validate(text) {
      const enc = new TextEncoder().encode(text)
      const ptr = instance.exports.__heap_base ? Number(instance.exports.__heap_base) : 1024
      if (mem.buffer.byteLength < ptr + enc.length) mem.grow(1)
      new Uint8Array(mem.buffer, ptr, enc.length).set(enc)
      const fn = instance.exports.nqsv_validate_wasm
      return fn(ptr, enc.length) === 0
    }
  }
}
