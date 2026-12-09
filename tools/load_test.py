# Copyright (c) 2026 Rat431 development
# MIT License
# SPDX-License-Identifier: MIT
# See LICENSE for the full license text.
"""Local TCP echo load check; Python 3.9+. Only use against authorized targets."""
import argparse
import asyncio
import time
import math

async def echo(reader, writer):
    try:
        while True:
            data = await reader.read(65536)
            if not data:
                break
            writer.write(data)
            await writer.drain()
    except (OSError, asyncio.CancelledError):
        pass
    finally:
        writer.close()
        try:
            await writer.wait_closed()
        except OSError:
            pass

async def server(args):
    srv = await asyncio.start_server(echo, args.host, args.port, backlog=4096)
    print(f'Echo server on {args.host}:{args.port}', flush=True)
    async with srv:
        await srv.serve_forever()

async def run(args):
    payload = b'x' * args.chunk
    counters = dict(connected=0, failed=0, roundtrips=0, bytes=0)
    # Fixed histogram (milliseconds) avoids retaining every latency sample.
    bounds = [1,2,5,10,20,50,100,200,500,1000,2000,5000,10000,float('inf')]
    buckets = [0] * len(bounds)
    start = time.monotonic()
    end = start + args.seconds
    async def client():
        writer = None
        try:
            reader, writer = await asyncio.wait_for(asyncio.open_connection(args.host,args.port),10)
            counters['connected'] += 1
            while time.monotonic() < end:
                tick = time.monotonic()
                writer.write(payload)
                await asyncio.wait_for(writer.drain(),10)
                reply = await asyncio.wait_for(reader.readexactly(len(payload)),10)
                if reply != payload:
                    raise ValueError('echo mismatch')
                elapsed = (time.monotonic()-tick)*1000
                idx = next(i for i,b in enumerate(bounds) if elapsed <= b)
                buckets[idx] += 1
                counters['roundtrips'] += 1
                counters['bytes'] += 2*len(payload)
        except (OSError, asyncio.TimeoutError, asyncio.IncompleteReadError, ValueError):
            counters['failed'] += 1
        finally:
            if writer:
                writer.close()
                try:
                    await writer.wait_closed()
                except OSError:
                    pass
    await asyncio.gather(*(client() for _ in range(args.clients)))
    duration = time.monotonic()-start
    print(f"Connected {counters['connected']}/{args.clients}; failed clients {counters['failed']}; round trips {counters['roundtrips']}")
    print(f"Elapsed {duration:.2f}s; combined echo traffic {counters['bytes']/1048576/duration:.2f} MiB/s")
    if counters['roundtrips']:
        target = math.ceil(counters['roundtrips']*0.95)
        acc = 0
        for bound,n in zip(bounds,buckets):
            acc += n
            if acc >= target:
                print(f'Approximate p95 RTT <= {bound} ms')
                break
    return int(bool(counters['failed']) or not counters['roundtrips'])

def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('mode', choices=['echo','run'])
    parser.add_argument('--host', default='127.0.0.1')
    parser.add_argument('--port', type=int, required=True)
    parser.add_argument('--clients', type=int, default=128)
    parser.add_argument('--seconds', type=float, default=15)
    parser.add_argument('--chunk', type=int, default=16384)
    args = parser.parse_args()
    if not (1 <= args.port <= 65535 and 1 <= args.clients <= 16384 and 0 < args.seconds <= 86400 and 1 <= args.chunk <= 1048576):
        parser.error('Invalid port, client count, duration or chunk size')
    try:
        return asyncio.run(server(args) if args.mode == 'echo' else run(args))
    except KeyboardInterrupt:
        return 0

if __name__ == '__main__':
    raise SystemExit(main())
