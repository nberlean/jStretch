// swift-tools-version: 6.0
import PackageDescription

let package = Package(
    name: "JStretchKit",
    platforms: [.macOS(.v12)],
    products: [.library(name: "JStretchKit", targets: ["JStretchKit"])],
    targets: [
        .binaryTarget(name: "JStretchCore", path: "JStretchCore.xcframework"),
        .target(name: "JStretchKit", dependencies: ["JStretchCore"], path: "Sources/JStretchKit"),
    ]
)
