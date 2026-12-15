// Draws the Sho icon: 書 in Shippori Mincho on ivory paper.
// swift make-icon.swift <fonts dir> <out.png>
import AppKit
import CoreText
let fontDir = CommandLine.arguments[1]
let out = CommandLine.arguments[2]
CTFontManagerRegisterFontsForURL(URL(fileURLWithPath: fontDir + "/ShipporiMincho-Bold.ttf") as CFURL, .process, nil)
let size: CGFloat = 1024
let img = NSImage(size: NSSize(width: size, height: size))
img.lockFocus()
let ctx = NSGraphicsContext.current!.cgContext
let body = NSRect(x: 100, y: 100, width: 824, height: 824)
let shape = NSBezierPath(roundedRect: body, xRadius: 185, yRadius: 185)
ctx.setShadow(offset: CGSize(width: 0, height: -10), blur: 24, color: NSColor(white: 0, alpha: 0.28).cgColor)
NSColor(srgbRed: 0.965, green: 0.945, blue: 0.905, alpha: 1).setFill()
shape.fill()
ctx.setShadow(offset: .zero, blur: 0, color: nil)
let font = NSFont(name: "ShipporiMincho-Bold", size: 560)!
let glyph = NSAttributedString(string: "書", attributes: [.font: font, .foregroundColor: NSColor(white: 0.07, alpha: 1)])
let g = glyph.size()
glyph.draw(at: NSPoint(x: (size - g.width) / 2, y: (size - g.height) / 2 + 22))
img.unlockFocus()
let rep = NSBitmapImageRep(data: img.tiffRepresentation!)!
try! rep.representation(using: .png, properties: [:])!.write(to: URL(fileURLWithPath: out))
