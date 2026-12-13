// Records the sound one running application plays (macOS ScreenCaptureKit) to a WAV file.
// Nothing is installed and the system output device is not changed.
//
//   appaudio <pid> <out.wav>        records until it receives SIGINT / SIGTERM
//
// Output: 32-bit float stereo, 48 kHz. macOS asks for Screen Recording permission the first time.
import AVFoundation
import Foundation
import ScreenCaptureKit

final class Recorder: NSObject, SCStreamOutput, SCStreamDelegate {
    let handle: FileHandle
    var bytes: UInt32 = 0
    let lock = NSLock()

    init(path: String) {
        FileManager.default.createFile(atPath: path, contents: nil)
        handle = FileHandle(forWritingAtPath: path)!
        super.init()
        handle.write(header(dataBytes: 0))
    }

    func header(dataBytes: UInt32) -> Data {
        var d = Data()
        func u32(_ v: UInt32) { var x = v.littleEndian; d.append(Data(bytes: &x, count: 4)) }
        func u16(_ v: UInt16) { var x = v.littleEndian; d.append(Data(bytes: &x, count: 2)) }
        d.append("RIFF".data(using: .ascii)!); u32(36 + dataBytes)
        d.append("WAVEfmt ".data(using: .ascii)!); u32(16); u16(3); u16(2); u32(48000); u32(48000 * 8); u16(8); u16(32)
        d.append("data".data(using: .ascii)!); u32(dataBytes)
        return d
    }

    func stream(_ stream: SCStream, didOutputSampleBuffer sampleBuffer: CMSampleBuffer, of type: SCStreamOutputType) {
        guard type == .audio, sampleBuffer.isValid else { return }
        try? sampleBuffer.withAudioBufferList { list, _ in
            let frames = Int(sampleBuffer.numSamples)
            guard frames > 0, list.count > 0 else { return }
            var out = [Float](repeating: 0, count: frames * 2)
            if list.count >= 2 {
                // planar float
                let l = list[0].mData!.assumingMemoryBound(to: Float.self)
                let r = list[1].mData!.assumingMemoryBound(to: Float.self)
                for i in 0..<frames { out[2 * i] = l[i]; out[2 * i + 1] = r[i] }
            } else {
                let ch = Int(list[0].mNumberChannels)
                let p = list[0].mData!.assumingMemoryBound(to: Float.self)
                for i in 0..<frames { out[2 * i] = p[i * ch]; out[2 * i + 1] = p[i * ch + (ch > 1 ? 1 : 0)] }
            }
            let data = out.withUnsafeBufferPointer { Data(buffer: $0) }
            lock.lock()
            handle.write(data)
            bytes += UInt32(data.count)
            lock.unlock()
        }
    }

    func stream(_ stream: SCStream, didStopWithError error: Error) {
        FileHandle.standardError.write("appaudio: stream stopped: \(error.localizedDescription)\n".data(using: .utf8)!)
        finish()
        exit(1)
    }

    func finish() {
        lock.lock()
        handle.seek(toFileOffset: 0)
        handle.write(header(dataBytes: bytes))
        try? handle.close()
        lock.unlock()
    }
}

let args = CommandLine.arguments
guard args.count == 3, let pid = Int32(args[1]) else {
    FileHandle.standardError.write("usage: appaudio <pid> <out.wav>\n".data(using: .utf8)!)
    exit(2)
}
let recorder = Recorder(path: args[2])
var streamRef: SCStream?

Task {
    do {
        let content = try await SCShareableContent.excludingDesktopWindows(false, onScreenWindowsOnly: false)
        guard let app = content.applications.first(where: { $0.processID == pid }), let display = content.displays.first else {
            FileHandle.standardError.write("appaudio: no application with pid \(pid)\n".data(using: .utf8)!)
            exit(1)
        }
        let filter = SCContentFilter(display: display, including: [app], exceptingWindows: [])
        let config = SCStreamConfiguration()
        config.capturesAudio = true
        config.sampleRate = 48000
        config.channelCount = 2
        config.excludesCurrentProcessAudio = true
        config.width = 2
        config.height = 2
        config.minimumFrameInterval = CMTime(value: 1, timescale: 1)
        let stream = SCStream(filter: filter, configuration: config, delegate: recorder)
        try stream.addStreamOutput(recorder, type: .audio, sampleHandlerQueue: DispatchQueue(label: "appaudio"))
        try await stream.startCapture()
        streamRef = stream
        print("appaudio: recording pid \(pid)")
        fflush(stdout)
    } catch {
        FileHandle.standardError.write("appaudio: \(error.localizedDescription)\n".data(using: .utf8)!)
        exit(1)
    }
}

for sig in [SIGINT, SIGTERM] {
    signal(sig, SIG_IGN)
    let src = DispatchSource.makeSignalSource(signal: sig, queue: .main)
    src.setEventHandler {
        Task {
            try? await streamRef?.stopCapture()
            recorder.finish()
            exit(0)
        }
    }
    src.resume()
    _ = Unmanaged.passRetained(src)
}
dispatchMain()
