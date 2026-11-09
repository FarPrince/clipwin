import QtQuick
import M3E

// A picture with antialiased rounded corners. Size this item to the picture's
// aspect ratio. It stays empty until the image has been decoded.
Item {
    id: picture

    property string source: ""
    property real radius: Theme.sm

    Image {
        id: image
        objectName: "decodedImage"
        anchors.fill: parent
        source: picture.source
        sourceSize: Qt.size(picture.width, picture.height)
        asynchronous: true
        visible: false
    }

    ShaderEffect {
        anchors.fill: parent
        visible: image.status === Image.Ready
        opacity: 0
        NumberAnimation on opacity {
            running: image.status === Image.Ready
            to: 1
            duration: Motion.reduced ? 0 : Theme.effects
        }
        property variant source: image
        property size size: Qt.size(width, height)
        property real radius: picture.radius
        fragmentShader: Qt.resolvedUrl("shaders/rounded.frag.qsb")
    }
}
