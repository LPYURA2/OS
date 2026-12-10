"""Original valid format fixtures for installed Deep Drop acceptance."""
import math
import struct
import subprocess
import wave
from zipfile import ZipFile, ZIP_DEFLATED


def make_fixtures(out):
    out.mkdir()
    # Names are deliberately decreasing in alphabetical order. Each new
    # fixture becomes the first row in the existing Downloads name view.
    photo = out / "a4-photo.jpg"
    document = out / "a3-document.docx"
    music = out / "a2-music.wav"
    video = out / "a1-video.mp4"
    source = "testsrc2=size=320x240:rate=12"
    common = ["ffmpeg", "-nostdin", "-v", "error", "-f", "lavfi", "-i", source]
    subprocess.run(common + ["-frames:v", "1", "-c:v", "mjpeg", "-threads", "1", str(photo)], check=True)
    subprocess.run(common + ["-t", "2", "-c:v", "mpeg4", "-threads", "1", "-pix_fmt", "yuv420p",
                             "-movflags", "+faststart", str(video)], check=True)
    # A real, minimal WordprocessingML document, not a renamed text file.
    with ZipFile(document, "x", ZIP_DEFLATED) as z:
        z.writestr("[Content_Types].xml", """<?xml version="1.0" encoding="UTF-8"?>
<Types xmlns="http://schemas.openxmlformats.org/package/2006/content-types">
<Default Extension="rels" ContentType="application/vnd.openxmlformats-package.relationships+xml"/>
<Default Extension="xml" ContentType="application/xml"/>
<Override PartName="/word/document.xml" ContentType="application/vnd.openxmlformats-officedocument.wordprocessingml.document.main+xml"/>
</Types>""")
        z.writestr("_rels/.rels", """<?xml version="1.0" encoding="UTF-8"?>
<Relationships xmlns="http://schemas.openxmlformats.org/package/2006/relationships">
<Relationship Id="rId1" Type="http://schemas.openxmlformats.org/officeDocument/2006/relationships/officeDocument" Target="word/document.xml"/>
</Relationships>""")
        z.writestr("word/document.xml", """<?xml version="1.0" encoding="UTF-8"?>
<w:document xmlns:w="http://schemas.openxmlformats.org/wordprocessingml/2006/main"><w:body>
<w:p><w:r><w:t>StyleOS Deep Drop document fixture.</w:t></w:r></w:p><w:sectPr/>
</w:body></w:document>""")
    # Original short melody, PCM WAV, with an envelope at note boundaries.
    rate = 22050
    frames = bytearray()
    for note in (261.63, 329.63, 392.0, 523.25, 392.0, 329.63, 293.66, 261.63):
        length = rate // 3
        for i in range(length):
            gain = min(1.0, i / 220, (length - 1 - i) / 220)
            frames.extend(struct.pack("<h", round(12000 * gain * math.sin(2 * math.pi * note * i / rate))))
    with wave.open(str(music), "wb") as w:
        w.setparams((1, 2, rate, 0, "NONE", "not compressed"))
        w.writeframes(frames)
    return (photo, document, music, video)
