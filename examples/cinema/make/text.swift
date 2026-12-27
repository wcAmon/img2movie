// 用系統的字型把一行字畫成灰階圖（白字黑底），給 trace.py 描輪廓。用法：text 字型 大小 文字 輸出.pgm
import Foundation
import CoreText
import CoreGraphics
let a = CommandLine.arguments, size = CGFloat(Double(a[2])!)
let font = CTFontCreateWithName(a[1] as CFString, size, nil)
let line = CTLineCreateWithAttributedString(NSAttributedString(string: a[3], attributes: [NSAttributedString.Key(kCTFontAttributeName as String): font, NSAttributedString.Key(kCTForegroundColorAttributeName as String): CGColor(gray: 1, alpha: 1)]))
var asc: CGFloat = 0, desc: CGFloat = 0, lead: CGFloat = 0
let wd = CTLineGetTypographicBounds(line, &asc, &desc, &lead), pad: CGFloat = 6
let w = Int(CGFloat(wd) + pad * 2), h = Int(asc + desc + pad * 2)
let c = CGContext(data: nil, width: w, height: h, bitsPerComponent: 8, bytesPerRow: w, space: CGColorSpaceCreateDeviceGray(), bitmapInfo: 0)!
c.setFillColor(gray: 0, alpha: 1); c.fill(CGRect(x: 0, y: 0, width: w, height: h)); c.textPosition = CGPoint(x: pad, y: desc + pad); CTLineDraw(line, c)
var d = Data("P5\n\(w) \(h)\n255\n".utf8); d.append(Data(bytes: c.data!, count: w * h)); try! d.write(to: URL(fileURLWithPath: a[4]))
print(CTFontCopyPostScriptName(font), w, h)
