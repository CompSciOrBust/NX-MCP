#!/usr/bin/env python3
"""Stdio-to-USB MCP bridge for NX-MCP (requires pyusb)."""

import argparse
import struct
import sys

import usb.core
import usb.util

MAGIC = 0x434D584E  # "NXMC" little-endian
OP_MCP_RPC = 0x01
STATUS_OK = 0x00
STATUS_NO_CONTENT = 0x01
STATUS_ERROR = 0x02

SWITCH_VID = 0x057E
LIBNX_USB_PID = 0x3000

# Keep framing constants in sync with server/usb/usb_protocol.hpp.
HDR_STRUCT = struct.Struct("<IBBHI")  # magic, op/status, flags/rsv, rsv, len
MAX_PAYLOAD_SIZE = 256 * 1024
MAX_RESPONSE_SIZE = 4 * 1024 * 1024
IO_BUFFER_SIZE = 0x1000
WRITE_TIMEOUT_MS = 30_000
DEFAULT_RESPONSE_TIMEOUT_MS = 120_000


def find_endpoints(dev):
    try:
        cfg = dev.get_active_configuration()
    except usb.core.USBError:
        dev.set_configuration()
        cfg = dev.get_active_configuration()
    intf = cfg[(0, 0)]

    def is_bulk(endpoint, direction):
        return (
            usb.util.endpoint_type(endpoint.bmAttributes) == usb.util.ENDPOINT_TYPE_BULK
            and usb.util.endpoint_direction(endpoint.bEndpointAddress) == direction
        )

    ep_out = usb.util.find_descriptor(
        intf, custom_match=lambda e: is_bulk(e, usb.util.ENDPOINT_OUT)
    )
    ep_in = usb.util.find_descriptor(
        intf, custom_match=lambda e: is_bulk(e, usb.util.ENDPOINT_IN)
    )
    if ep_out is None or ep_in is None:
        raise RuntimeError("Could not find bulk IN/OUT endpoints")
    return ep_in, ep_out


def read_exact(ep_in, size, timeout):
    buf = bytearray()
    while len(buf) < size:
        chunk = ep_in.read(min(size - len(buf), IO_BUFFER_SIZE), timeout=timeout)
        if not chunk:
            raise RuntimeError("USB read returned no data")
        buf.extend(chunk)
    return bytes(buf)


def write_exact(ep_out, data):
    offset = 0
    while offset < len(data):
        chunk = data[offset : offset + IO_BUFFER_SIZE]
        count = ep_out.write(chunk, timeout=WRITE_TIMEOUT_MS)
        if not 0 < count <= len(chunk):
            raise RuntimeError("USB write did not make progress")
        offset += count


def exchange(ep_in, ep_out, payload, response_timeout):
    if len(payload) > MAX_PAYLOAD_SIZE:
        raise RuntimeError(f"USB request exceeds {MAX_PAYLOAD_SIZE} bytes")
    write_exact(ep_out, HDR_STRUCT.pack(MAGIC, OP_MCP_RPC, 0, 0, len(payload)))
    write_exact(ep_out, payload)

    raw_hdr = read_exact(ep_in, HDR_STRUCT.size, response_timeout)
    magic, status, flags, reserved, resp_len = HDR_STRUCT.unpack(raw_hdr)
    if magic != MAGIC or flags != 0 or reserved != 0:
        raise RuntimeError("Invalid USB response header")
    if status not in (STATUS_OK, STATUS_NO_CONTENT, STATUS_ERROR):
        raise RuntimeError(f"Unknown USB response status: {status:#x}")
    if resp_len > MAX_RESPONSE_SIZE:
        raise RuntimeError("USB response exceeds maximum size")
    if status == STATUS_NO_CONTENT and resp_len != 0:
        raise RuntimeError("USB notification response contained a body")

    body = read_exact(ep_in, resp_len, response_timeout)
    if status == STATUS_ERROR:
        raise RuntimeError(f"NX-MCP USB transport error: {body.decode('utf-8', 'replace')}")
    if status == STATUS_NO_CONTENT:
        return None
    if not body:
        raise RuntimeError("USB RPC response was empty")
    return body.decode("utf-8")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument(
        "--response-timeout-ms", type=int, default=DEFAULT_RESPONSE_TIMEOUT_MS,
        help="Timeout per USB response read in milliseconds (default: %(default)s)",
    )
    args = parser.parse_args()
    if args.response_timeout_ms <= 0:
        parser.error("--response-timeout-ms must be positive")

    dev = None
    try:
        dev = usb.core.find(idVendor=SWITCH_VID, idProduct=LIBNX_USB_PID)
        if dev is None:
            raise RuntimeError("Nintendo Switch (057e:3000) not found over USB")
        ep_in, ep_out = find_endpoints(dev)
        for line in sys.stdin:
            line = line.strip()
            if not line:
                continue
            response = exchange(ep_in, ep_out, line.encode("utf-8"), args.response_timeout_ms)
            if response is not None:
                print(response, flush=True)
    except (RuntimeError, usb.core.USBError, UnicodeError) as exc:
        print(f"usb_bridge: {exc}", file=sys.stderr)
        return 1
    finally:
        if dev is not None:
            usb.util.dispose_resources(dev)
    return 0


if __name__ == "__main__":
    sys.exit(main())
