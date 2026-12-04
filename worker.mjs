// SPDX-License-Identifier: 0BSD
import {parentPort,workerData as d} from 'node:worker_threads';
import {readBlock} from './index.mjs';
parentPort.postMessage(d.ids.map(n=>[n,readBlock(d.path,d.index,n,d.input,d.options)]));
