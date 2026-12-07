import { validateNqsv } from './nqsv.mjs'
if (!validateNqsv('id name score\n1 alice 95\n2 bob 88\n')) process.exit(1)
console.log('JS_NQSV_OK')
