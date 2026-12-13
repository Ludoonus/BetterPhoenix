// SPDX-License-Identifier: Apache-2.0
R"JS(
    // Web TextEncoder for both plugin formats. Never split a UTF-8 sequence
    // when the destination fills. The read count is in UTF-16 code units.
    function encodeUtf8(text, target) {
        let read = 0, written = 0;
        while (read < text.length) {
            let cp = text.codePointAt(read);
            if (cp >= 0xd800 && cp <= 0xdfff) cp = 0xfffd;
            const width = cp < 0x80 ? 1 : cp < 0x800 ? 2 : cp < 0x10000 ? 3 : 4;
            if (width > target.length - written) break;
            read += width === 4 ? 2 : 1;
            if (width === 1) {
                target[written++] = cp;
                continue;
            }
            const prefix = width === 2 ? 0xc0 : width === 3 ? 0xe0 : 0xf0;
            target[written++] = prefix | (cp >> (6 * (width - 1)));
            for (let remaining = width - 2; remaining >= 0; --remaining)
                target[written++] = 0x80 | ((cp >> (6 * remaining)) & 63);
        }
        return { read, written };
    }
    class TextEncoder {
        get encoding() { return "utf-8"; }
        encode(input = "") {
            const text = "" + input;
            const bytes = new Uint8Array(text.length * 3);
            const { written } = encodeUtf8(text, bytes);
            return written === bytes.length ? bytes : bytes.slice(0, written);
        }
        encodeInto(input, destination) {
            if (!(destination instanceof Uint8Array)) throw new TypeError("Expected a Uint8Array");
            return encodeUtf8("" + input, destination);
        }
    };
    class TextDecoder {
        #carry = new Uint8Array(0);
        #first = true;
        constructor(label = "utf-8", options = {}) {
            if (!/^(?:utf-?8|unicode-1-1-utf-8)$/i.test(String(label).trim()))
                throw RangeError("Only UTF-8 decoding is supported");
            this.fatal = !!options.fatal;
            this.ignoreBOM = !!options.ignoreBOM;
        }
        get encoding() { return "utf-8"; }
        decode(input = new Uint8Array(0), options = {}) {
            if (!ArrayBuffer.isView(input) && !(input instanceof ArrayBuffer))
                throw TypeError("Expected a byte buffer");
            let bytes = input instanceof ArrayBuffer ? new Uint8Array(input)
                : new Uint8Array(input.buffer, input.byteOffset, input.byteLength);
            if (this.#carry.length) {
                const joined = new Uint8Array(this.#carry.length + bytes.length);
                joined.set(this.#carry);
                joined.set(bytes, this.#carry.length);
                this.#carry = new Uint8Array(0);
                bytes = joined;
            }
            if (options.stream && bytes.length) {
                let end = bytes.length - 1;
                while (end > 0 && end > bytes.length - 4 && (bytes[end] & 0xc0) === 0x80) --end;
                const b = bytes[end];
                const needed = b < 0xc2 || b > 0xf4 ? 1 : b < 0xe0 ? 2 : b < 0xf0 ? 3 : 4;
                if (end + needed > bytes.length) {
                    this.#carry = bytes.slice(end);
                    bytes = bytes.subarray(0, end);
                }
            }
            const text = decodeBytes(bytes.buffer, bytes.byteOffset, bytes.length, this.fatal);
            const bom = this.#first && !this.ignoreBOM && text.charCodeAt(0) === 0xfeff;
            this.#first = !options.stream || this.#first && !text.length;
            return bom ? text.slice(1) : text;
        }
    };
)JS"
