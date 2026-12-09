"""Prepare the external Butterscotch-YYC Vita data from the Sonic 1.2.8 ARMv7 APK."""
import argparse
import bz2
import hashlib
import io
import re
import struct
import subprocess
import tempfile
import zipfile
from pathlib import Path, PurePosixPath

from PIL import Image

from media import (ATLAS_PATH, ATLAS_MAGIC, ATLAS_COUNT, ATLAS_ENTRY, BC3, RGBA4444, MUSIC_PCM,
                   PALETTE8, encode_atlas, encode_music, pack_atlas_pixels, reduce_pcm)
from text_shaders import patch_shaders

SOURCE = Path(__file__).resolve().parent
APK_SHA = 'e34117b98e5c7e26f05f1fed185c26847b503b15c2851a27a278bca3fb496df6'
PREFIX = 'stt-yyc/'
GAME = 'assets/game.droid'
AUDIO = re.compile(r'assets/audiogroup([0-9]+)\.dat')


def require(condition, detail):
    if not condition:
        raise ValueError(detail)


def u32(data, pos):
    return struct.unpack_from('<I', data, pos)[0]


def set32(data, pos, value):
    struct.pack_into('<I', data, pos, value)


def align(data, boundary):
    data.extend(bytes(-len(data) % boundary))


def chunks(data):
    require(data[:4] == b'FORM' and u32(data, 4) == len(data) - 8, 'Invalid FORM')
    cursor = 8
    while cursor < len(data):
        end = cursor + 8 + u32(data, cursor + 4)
        require(end <= len(data), 'Chunk outside FORM')
        yield data[cursor:cursor + 4], cursor, end
        cursor = end


def index(data, start):
    count = u32(data, start + 8)
    return struct.unpack_from(f'<{count}I', data, start + 12)


def texture_image(blob, decoder):
    if blob.startswith(b'\x89PNG'):
        return Image.open(io.BytesIO(blob)).convert('RGBA')
    require(blob[:4] == b'2zoq', 'Unexpected texture format')
    width, height, size = struct.unpack_from('<HHI', blob, 4)
    qoi = bz2.decompress(blob[12:])
    require(len(qoi) == size and qoi[:8] == b'fioq' + blob[4:8], 'Invalid QOI header')
    pixels = subprocess.check_output([decoder, str(width * height)],
                                     input=qoi[12:12 + u32(qoi, 8)])
    require(len(pixels) == width * height * 4, 'Incomplete texture')
    return Image.frombytes('RGBA', (width, height), pixels)


def externalize(data, start, decoder, atlas_path):
    entries = index(data, start)
    require(len(entries) == ATLAS_COUNT, 'Unexpected texture page count')
    out = bytearray(data[:min(u32(data, entry + 12) for entry in entries)])
    records = []
    with atlas_path.open('w+b') as atlas:
        atlas.write(ATLAS_MAGIC + struct.pack('<I', len(entries)) + bytes(ATLAS_ENTRY.size * len(entries)))
        for number, entry in enumerate(entries):
            size, pointer = struct.unpack_from('<II', data, entry + 8)
            image = texture_image(data[pointer:pointer + size], decoder)
            fmt, pixels, bc_error, r4_error = encode_atlas(image, number)
            stored = pack_atlas_pixels(pixels)
            records.append(ATLAS_ENTRY.pack(image.width, image.height, fmt, atlas.tell(), len(stored)))
            atlas.write(stored)
            label = {BC3: 'BC3', PALETTE8: 'P8', RGBA4444: 'RGBA4444'}[fmt]
            print(f'Texture page {number:02}: {image.width}x{image.height} {label}, '
                  f'BC3/RGBA4444 mean errors {bc_error[0]:.2f}/{r4_error[0]:.2f}', flush=True)

            # Preserve TXTR IDs and the two-pixel external page markers.
            marker = Image.frombytes('RGBA', (2, 1),
                                     bytes([0xde, 0xad, 0xbf, 0xff, number, 0, 0, 255]))
            encoded = io.BytesIO()
            marker.save(encoded, 'PNG')
            marker_bytes = encoded.getvalue()
            align(out, 128)
            struct.pack_into('<II', out, entry + 8, len(marker_bytes), len(out))
            out.extend(marker_bytes)
        atlas.seek(8)
        atlas.write(b''.join(records))
    align(out, 128)
    set32(out, start + 4, len(out) - start - 8)
    return out


def rebuild_bank(data, decoder, atlas_path, group):
    out = bytearray(data[:8])
    for name, start, end in chunks(data):
        if name == b'TXTR':
            out = externalize(data, start, decoder, atlas_path)
        elif name == b'AUDO':
            require(end == len(data), 'AUDO must be the final chunk')
            entries = index(data, start)
            new_start = len(out)
            out.extend(b'AUDO' + bytes(4) + struct.pack('<I', len(entries)) + bytes(4 * len(entries)))
            for i, pointer in enumerate(entries):
                align(out, 4)
                size = u32(data, pointer)
                source = data[pointer + 4:pointer + 4 + size]
                sample = encode_music(source) if (group, i) in MUSIC_PCM else reduce_pcm(source)
                set32(out, new_start + 12 + i * 4, len(out))
                out.extend(struct.pack('<I', len(sample)) + sample)
            set32(out, new_start + 4, len(out) - new_start - 8)
        else:
            require(len(out) == start, 'Unsupported chunk order')
            out.extend(data[start:end])
    set32(out, 4, len(out) - 8)
    return out


def defer_embedded_vorbis(data, apk):
    offsets = {name: start for name, start, _ in chunks(data)}
    samples = {0: index(data, offsets[b'AUDO'])}
    banks = {0: data}
    out = bytearray(data)
    updated = 0
    changed_music = set()
    for entry in index(data, offsets[b'SOND']):
        flag = u32(data, entry + 4)
        group, sample = struct.unpack_from('<Ii', data, entry + 28)
        if (group, sample) in MUSIC_PCM:
            require(flag == 0x65, 'Unexpected PCM music flag')
            set32(out, entry + 4, 0x66)
            changed_music.add((group, sample))
            continue
        if flag != 0x67:
            continue
        if group not in banks:
            bank = apk.read(f'assets/audiogroup{group}.dat')
            banks[group] = bank
            start = next(start for name, start, _ in chunks(bank) if name == b'AUDO')
            samples[group] = index(bank, start)
        require(0 <= sample < len(samples[group]), 'Invalid embedded audio sample index')
        sample_offset = samples[group][sample] + 4
        require(banks[group][sample_offset:sample_offset + 4] == b'OggS',
                'Unexpected embedded audio payload')
        # 0x66 selects compressed playback without changing group or sample IDs.
        set32(out, entry + 4, 0x66)
        updated += 1
    require(updated == 89 and changed_music == MUSIC_PCM, 'Unexpected audio inventory')
    return bytes(out)


def prepare(apk, output, cc, force):
    require(apk.resolve() != output.resolve(), 'Specify different APK and output paths')
    require(force or not output.exists(), f'{output} already exists. Use --force to replace it.')
    with apk.open('rb') as stream:
        actual = hashlib.file_digest(stream, 'sha256').hexdigest()
    require(actual == APK_SHA, f'Unsupported APK SHA-256 {actual}. Expected the original 1.2.8 ARMv7 APK.')

    output.parent.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(prefix='stt-yyc-', dir=output.parent) as temp:
        work = Path(temp)
        decoder = work / 'qoi.exe'
        subprocess.run([cc, '-O2', str(SOURCE / 'qoi.c'), '-o', str(decoder)], check=True)
        atlas = work / 'atlases.bin'
        staged = work / 'data.zip'
        with zipfile.ZipFile(apk) as android, zipfile.ZipFile(
                staged, 'w', compression=zipfile.ZIP_DEFLATED, compresslevel=5) as pack:
            names = sorted(entry.filename for entry in android.infolist()
                           if entry.filename.startswith('assets/') and not entry.is_dir())
            require(len(names) == len(set(names)), 'Duplicate APK asset paths')
            require(GAME in names and ATLAS_PATH not in names, 'Unexpected APK asset inventory')
            groups = {int(match[1]) for name in names if (match := AUDIO.fullmatch(name))}
            require(groups == set(range(1, 40)), 'Expected audio groups 1 through 39')
            for name in names:
                path = PurePosixPath(name)
                require(name == path.as_posix() and '..' not in path.parts and '\\' not in name
                        and ':' not in name, f'Unsafe APK member {name}')
                require(path.suffix.lower() not in {'.apk', '.so', '.dex'}, f'Unexpected library asset {name}')
                data = android.read(name)
                match = AUDIO.fullmatch(name)
                if name == GAME:
                    print('Preparing game.droid and external texture pages', flush=True)
                    data = defer_embedded_vorbis(patch_shaders(data), android)
                    data = rebuild_bank(data, decoder, atlas, 0)
                elif match:
                    data = rebuild_bank(data, decoder, atlas, int(match[1]))
                pack.writestr(PREFIX + name, data)
            pack.writestr(PREFIX + ATLAS_PATH, atlas.read_bytes())

        with zipfile.ZipFile(staged) as pack:
            require(pack.testzip() is None, 'Data ZIP failed CRC validation')
            require(set(pack.namelist()) == {PREFIX + name for name in [*names, ATLAS_PATH]},
                    'Output asset inventory differs from the APK')
        require(force or not output.exists(), f'{output} was created during packaging')
        staged.replace(output)
    print(f'Created {output}. Extract it into ux0:data/.')


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('apk', type=Path, help='Original Sonic 1.2.8 ARMv7 APK')
    parser.add_argument('output', type=Path, nargs='?', default=Path('Butterscotch-YYC-data.zip'))
    parser.add_argument('--cc', default='cc', help='Host C compiler for the GameMaker texture decoder')
    parser.add_argument('--force', action='store_true', help='Replace the selected output ZIP if it exists')
    args = parser.parse_args()
    try:
        prepare(args.apk, args.output, args.cc, args.force)
    except (OSError, ValueError, zipfile.BadZipFile, subprocess.CalledProcessError) as error:
        parser.exit(1, f'Patcher failed: {error}\n')


if __name__ == '__main__':
    main()
