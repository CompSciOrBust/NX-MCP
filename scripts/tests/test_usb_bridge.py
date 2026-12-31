import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import usb_bridge as bridge


class ReadEndpoint:
    def __init__(self, data, chunk_size=7):
        self.data = data
        self.chunk_size = chunk_size

    def read(self, size, timeout):
        count = min(size, self.chunk_size)
        chunk, self.data = self.data[:count], self.data[count:]
        if size > bridge.IO_BUFFER_SIZE or timeout <= 0:
            raise AssertionError("Invalid USB read parameters")
        return chunk


class WriteEndpoint:
    def __init__(self, chunk_size=1000):
        self.data = bytearray()
        self.chunk_size = chunk_size

    def write(self, data, timeout):
        if len(data) > bridge.IO_BUFFER_SIZE or timeout <= 0:
            raise AssertionError("Invalid USB write parameters")
        count = min(len(data), self.chunk_size)
        self.data.extend(data[:count])
        return count


def response(status, body=b"", magic=bridge.MAGIC):
    return bridge.HDR_STRUCT.pack(magic, status, 0, 0, len(body)) + body


class UsbBridgeTest(unittest.TestCase):
    def test_partial_transfers_and_page_sized_chunks(self):
        body = b"x" * (bridge.IO_BUFFER_SIZE * 3 + 17)
        output = WriteEndpoint()
        incoming = ReadEndpoint(response(bridge.STATUS_OK, body), chunk_size=733)
        self.assertEqual(bridge.exchange(incoming, output, body, 1000), body.decode())
        header = bridge.HDR_STRUCT.pack(bridge.MAGIC, bridge.OP_MCP_RPC, 0, 0, len(body))
        self.assertEqual(output.data, header + body)

    def test_notification_has_no_stdout_response(self):
        incoming = ReadEndpoint(response(bridge.STATUS_NO_CONTENT))
        self.assertIsNone(bridge.exchange(incoming, WriteEndpoint(), b"{}", 1000))

    def test_oversized_request_is_not_transmitted(self):
        output = WriteEndpoint()
        with self.assertRaisesRegex(RuntimeError, "request exceeds"):
            bridge.exchange(ReadEndpoint(b""), output, b"x" * (bridge.MAX_PAYLOAD_SIZE + 1), 1000)
        self.assertEqual(output.data, b"")

    def test_transport_error_is_not_an_rpc_response(self):
        incoming = ReadEndpoint(response(bridge.STATUS_ERROR, b'{"error":"invalid_header"}'))
        with self.assertRaisesRegex(RuntimeError, "invalid_header"):
            bridge.exchange(incoming, WriteEndpoint(), b"{}", 1000)

    def test_invalid_response_header(self):
        incoming = ReadEndpoint(response(bridge.STATUS_OK, magic=0))
        with self.assertRaisesRegex(RuntimeError, "Invalid USB response header"):
            bridge.exchange(incoming, WriteEndpoint(), b"{}", 1000)

    def test_truncated_response(self):
        incoming = ReadEndpoint(response(bridge.STATUS_OK, b"hello")[:-2])
        with self.assertRaisesRegex(RuntimeError, "no data"):
            bridge.exchange(incoming, WriteEndpoint(), b"{}", 1000)

    def test_zero_progress_write(self):
        with self.assertRaisesRegex(RuntimeError, "did not make progress"):
            bridge.exchange(ReadEndpoint(b""), WriteEndpoint(0), b"{}", 1000)

    def test_oversized_response(self):
        header = bridge.HDR_STRUCT.pack(bridge.MAGIC, bridge.STATUS_OK, 0, 0, bridge.MAX_RESPONSE_SIZE + 1)
        with self.assertRaisesRegex(RuntimeError, "response exceeds"):
            bridge.exchange(ReadEndpoint(header), WriteEndpoint(), b"{}", 1000)


if __name__ == "__main__":
    unittest.main()
