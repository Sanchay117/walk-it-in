// Regenerate the two native launcher sizes with "swift tools/Launcher.swift" on macOS.
import Foundation
import CoreGraphics
import ImageIO
import UniformTypeIdentifiers

for side in [60, 30] {
    let surface = CGContext(data: nil, width: side, height: side, bitsPerComponent: 8,
                            bytesPerRow: side*4, space: CGColorSpaceCreateDeviceRGB(),
                            bitmapInfo: CGImageAlphaInfo.premultipliedLast.rawValue)!
    let scale = CGFloat(side) / 60
    surface.scaleBy(x: scale, y: scale)
    surface.setFillColor(gray: 0, alpha: 1)
    surface.fillEllipse(in: CGRect(x: 0, y: 0, width: 60, height: 60))
    surface.setFillColor(red: 1, green: 2/3, blue: 0, alpha: 1)
    surface.fillEllipse(in: CGRect(x: 29, y: 26, width: 19, height: 19))
    surface.setLineCap(.round)
    surface.setLineJoin(.round)
    let ridge = [CGPoint(x: 7, y: 21), CGPoint(x: 22, y: 37),
                 CGPoint(x: 39, y: 20), CGPoint(x: 53, y: 33)]
    surface.setStrokeColor(gray: 0, alpha: 1)
    surface.setLineWidth(10)
    surface.addLines(between: ridge)
    surface.strokePath()
    surface.setLineWidth(5)
    surface.setStrokeColor(red: 1/3, green: 1, blue: 2/3, alpha: 1)
    surface.addLines(between: ridge)
    surface.strokePath()
    surface.setStrokeColor(gray: 1, alpha: 1)
    surface.addLines(between: [CGPoint(x: 18, y: 19), CGPoint(x: 23, y: 24)])
    surface.strokePath()

    let path = "Resources/icon_\(side)x\(side).png"
    let url = URL(fileURLWithPath: path)
    let output = CGImageDestinationCreateWithURL(url as CFURL, UTType.png.identifier as CFString, 1, nil)!
    CGImageDestinationAddImage(output, surface.makeImage()!, nil)
    precondition(CGImageDestinationFinalize(output))
}
