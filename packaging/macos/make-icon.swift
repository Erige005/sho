import AppKit
import CoreText
let fontURL = URL(fileURLWithPath: CommandLine.arguments[1])
let out = CommandLine.arguments[2]
CTFontManagerRegisterFontsForURL(fontURL as CFURL, .process, nil)
let size: CGFloat = 1024
let img = NSImage(size: NSSize(width: size, height: size))
img.lockFocus()
let ctx = NSGraphicsContext.current!.cgContext
// macOS icon grid: 824pt body inside 1024 canvas
let body = NSRect(x: 100, y: 100, width: 824, height: 824)
let shape = NSBezierPath(roundedRect: body, xRadius: 185, yRadius: 185)
ctx.setShadow(offset: CGSize(width: 0, height: -10), blur: 24, color: NSColor(white: 0, alpha: 0.28).cgColor)
NSColor(srgbRed: 0.965, green: 0.945, blue: 0.905, alpha: 1).setFill()
shape.fill()
ctx.setShadow(offset: .zero, blur: 0, color: nil)
// hairline page frame
NSColor(white: 0.08, alpha: 1).setStroke()
let frame = NSBezierPath(rect: body.insetBy(dx: 92, dy: 92))
frame.lineWidth = 5
frame.stroke()
// italic W
let font = NSFont(name: "EBGaramond-Italic", size: 470) ?? NSFont(name: "EB Garamond Italic", size: 470) ?? NSFont.systemFont(ofSize: 520)
let attrs: [NSAttributedString.Key: Any] = [.font: font, .foregroundColor: NSColor(white: 0.07, alpha: 1)]
let w = NSAttributedString(string: "W", attributes: attrs)
let ws = w.size()
w.draw(at: NSPoint(x: (size - ws.width) / 2 - 10, y: (size - ws.height) / 2 + 36))
// ink drop: round belly, point upwards
let cx: CGFloat = 662, cy: CGFloat = 300, r: CGFloat = 26
let drop = NSBezierPath()
drop.move(to: NSPoint(x: cx, y: cy + r * 2.5))
drop.curve(to: NSPoint(x: cx + r, y: cy), controlPoint1: NSPoint(x: cx + r * 0.25, y: cy + r * 1.6), controlPoint2: NSPoint(x: cx + r, y: cy + r * 0.9))
drop.appendArc(withCenter: NSPoint(x: cx, y: cy), radius: r, startAngle: 0, endAngle: 180, clockwise: true)
drop.curve(to: NSPoint(x: cx, y: cy + r * 2.5), controlPoint1: NSPoint(x: cx - r, y: cy + r * 0.9), controlPoint2: NSPoint(x: cx - r * 0.25, y: cy + r * 1.6))
drop.close()
NSColor(white: 0.07, alpha: 1).setFill()
drop.fill()
img.unlockFocus()
let rep = NSBitmapImageRep(data: img.tiffRepresentation!)!
try! rep.representation(using: .png, properties: [:])!.write(to: URL(fileURLWithPath: out))
