#import "ImageOcr.h"

#import <AppKit/AppKit.h>
#import <CoreGraphics/CoreGraphics.h>
#import <Foundation/Foundation.h>
#import <Vision/Vision.h>

#include <QImageReader>
#include <algorithm>
#include <cmath>

namespace vtx::ocr {

namespace {

QImage qimageFromNSImage(NSImage* nsImg) {
    if (!nsImg) return {};
    NSRect rect = NSMakeRect(0, 0, nsImg.size.width, nsImg.size.height);
    CGImageRef cg = [nsImg CGImageForProposedRect:&rect context:nil hints:nil];
    if (!cg) return {};

    size_t w = CGImageGetWidth(cg);
    size_t h = CGImageGetHeight(cg);
    if (w == 0 || h == 0) return {};

    QImage img(int(w), int(h), QImage::Format_RGBA8888);
    if (img.isNull()) return {};

    CGColorSpaceRef cs = CGColorSpaceCreateWithName(kCGColorSpaceSRGB);
    CGContextRef ctx = CGBitmapContextCreate(
        img.bits(), w, h, 8, size_t(img.bytesPerLine()), cs,
        uint32_t(kCGImageAlphaPremultipliedLast) | uint32_t(kCGBitmapByteOrder32Big));
    CGColorSpaceRelease(cs);
    if (!ctx) return {};

    CGContextDrawImage(ctx, CGRectMake(0, 0, CGFloat(w), CGFloat(h)), cg);
    CGContextRelease(ctx);
    return img;
}

CGImageRef createCGImageFromQImage(const QImage& src) {
    QImage rgba = src.convertToFormat(QImage::Format_RGBA8888);
    if (rgba.isNull()) return nullptr;

    // Upscale small screenshots so tiny symbols ('.', 'mH', 'cm²') recognize cleanly.
    if (rgba.width() < 1000 && rgba.height() < 1000 && rgba.width() > 0 && rgba.height() > 0) {
        int scale = (rgba.width() < 500 && rgba.height() < 500) ? 3 : 2;
        rgba = rgba.scaled(rgba.width() * scale, rgba.height() * scale,
                           Qt::KeepAspectRatio, Qt::SmoothTransformation);
    }

    NSData* data = [NSData dataWithBytes:rgba.constBits() length:size_t(rgba.sizeInBytes())];
    CGDataProviderRef provider = CGDataProviderCreateWithCFData((__bridge CFDataRef)data);
    if (!provider) return nullptr;

    CGColorSpaceRef cs = CGColorSpaceCreateWithName(kCGColorSpaceSRGB);
    CGImageRef cg = CGImageCreate(
        size_t(rgba.width()), size_t(rgba.height()), 8, 32, size_t(rgba.bytesPerLine()),
        cs, uint32_t(kCGBitmapByteOrderDefault) | uint32_t(kCGImageAlphaLast),
        provider, nullptr, false, kCGRenderingIntentDefault);

    CGColorSpaceRelease(cs);
    CGDataProviderRelease(provider);
    return cg;
}

} // namespace

QImage loadImageFile(const QString& path, QString* errorOut) {
    if (path.isEmpty()) {
        if (errorOut) *errorOut = QStringLiteral("Empty image file path.");
        return {};
    }

    QImageReader reader(path);
    reader.setAutoTransform(true);
    QImage img = reader.read();
    if (!img.isNull()) return img;

    @autoreleasepool {
        NSString* nsPath = path.toNSString();
        NSImage* nsImg = [[NSImage alloc] initWithContentsOfFile:nsPath];
        if (nsImg) {
            img = qimageFromNSImage(nsImg);
            if (!img.isNull()) return img;
        }
    }

    if (errorOut) {
        *errorOut = reader.errorString().isEmpty()
            ? QStringLiteral("Could not decode image file.")
            : reader.errorString();
    }
    return {};
}

OcrResult recognizeTextFromImage(const QImage& image) {
    OcrResult result;
    if (image.isNull()) {
        result.error = QStringLiteral("No image provided.");
        return result;
    }

    @autoreleasepool {
        CGImageRef cgImage = createCGImageFromQImage(image);
        if (!cgImage) {
            result.error = QStringLiteral("Failed to prepare image for OCR.");
            return result;
        }

        VNRecognizeTextRequest* request = [[VNRecognizeTextRequest alloc] init];
        request.recognitionLevel = VNRequestTextRecognitionLevelAccurate;
        request.usesLanguageCorrection = NO;
        request.recognitionLanguages = @[ @"en-US" ];
        request.customWords = @[
            @"Fs", @"Qts", @"Qes", @"Qms", @"Vas", @"Mms", @"Cms", @"Rms",
            @"Sd", @"Vd", @"Xmax", @"Xlim", @"BL", @"Bl", @"Le", @"Re",
            @"Znom", @"Pe", @"Pmax", @"SPL", @"USPL", @"Dd", @"Dia", @"Z1k",
            @"EBP", @"no", @"mH", @"cm2", @"cm²", @"mm2", @"mm²",
            @"in2", @"in²", @"ft3", @"ft³", @"dm3", @"dm³", @"mm/N",
            @"um/N", @"µm/N", @"Tm", @"Ns/m", @"ohm", @"ohms"
        ];

        NSError* err = nil;
        VNImageRequestHandler* handler = [[VNImageRequestHandler alloc] initWithCGImage:cgImage options:@{}];
        BOOL ok = [handler performRequests:@[ request ] error:&err];
        CGImageRelease(cgImage);

        if (!ok || err) {
            result.error = err ? QString::fromNSString(err.localizedDescription)
                               : QStringLiteral("Vision text recognition failed.");
            return result;
        }

        NSArray<VNRecognizedTextObservation*>* observations = request.results;
        for (VNRecognizedTextObservation* obs in observations) {
            VNRecognizedText* top = [obs topCandidates:1].firstObject;
            if (!top || top.string.length == 0) continue;

            CGRect box = obs.boundingBox;
            OcrLine line;
            line.text = QString::fromNSString(top.string).trimmed();
            line.x = box.origin.x;
            line.y = 1.0 - (box.origin.y + box.size.height); // flip Vision bottom-left to top-left
            line.width = box.size.width;
            line.height = box.size.height;
            line.confidence = top.confidence;
            if (!line.text.isEmpty()) result.lines.push_back(std::move(line));
        }

        std::sort(result.lines.begin(), result.lines.end(), [](const OcrLine& a, const OcrLine& b) {
            double dy = a.y - b.y;
            if (std::abs(dy) > 0.008) return a.y < b.y;
            return a.x < b.x;
        });
        result.ok = true;
    }
    return result;
}

} // namespace vtx::ocr
