// 找臉部特徵點（macOS 內建的 Vision）：landmarks 圖檔… → 每張一行 JSON。座標是像素，左上角是原點。
// 編譯：swiftc -O landmarks.swift -o landmarks
import AppKit
import Foundation
import Vision

func points(_ r: VNFaceLandmarkRegion2D?, _ w: Int, _ h: Int) -> [[Double]] {
    guard let r = r else { return [] }
    return r.pointsInImage(imageSize: CGSize(width: w, height: h)).map { [Double($0.x), Double(h) - Double($0.y)] }
}
for path in CommandLine.arguments.dropFirst() {
    guard let img = NSImage(contentsOfFile: path), let cg = img.cgImage(forProposedRect: nil, context: nil, hints: nil) else { print("{\"file\":\"\(path)\",\"error\":\"讀不了\"}"); continue }
    let w = cg.width, h = cg.height, rq = VNDetectFaceLandmarksRequest(); rq.revision = VNDetectFaceLandmarksRequestRevision3; rq.constellation = .constellation76Points
    do { try VNImageRequestHandler(cgImage: cg, options: [:]).perform([rq]) } catch { print("{\"file\":\"\(path)\",\"error\":\"\(error)\"}"); continue }
    guard let f = (rq.results ?? []).max(by: { $0.boundingBox.width < $1.boundingBox.width }), let l = f.landmarks else { print("{\"file\":\"\(path)\",\"error\":\"找不到臉\"}"); continue }
    let o: [String: Any] = ["file": path, "size": [w, h], "confidence": Double(f.confidence), "roll": f.roll?.doubleValue ?? 0, "yaw": f.yaw?.doubleValue ?? 0, "pitch": f.pitch?.doubleValue ?? 0,
        "contour": points(l.faceContour, w, h), "eyeA": points(l.leftEye, w, h), "eyeB": points(l.rightEye, w, h), "browA": points(l.leftEyebrow, w, h), "browB": points(l.rightEyebrow, w, h), "nose": points(l.nose, w, h), "crest": points(l.noseCrest, w, h),
        "median": points(l.medianLine, w, h), "lipOut": points(l.outerLips, w, h), "lipIn": points(l.innerLips, w, h), "pupilA": points(l.leftPupil, w, h), "pupilB": points(l.rightPupil, w, h)]
    if let d = try? JSONSerialization.data(withJSONObject: o), let s = String(data: d, encoding: .utf8) { print(s) }
}
