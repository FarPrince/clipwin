import QtQuick
import M3E

// Plasma's scrolling for a Flickable: a fixed step per wheel notch with a short
// glide, and touchpads followed directly, instead of Qt Quick's touch fling.
WheelHandler {
    id: handler

    property bool horizontal: false
    required property Flickable view // A Flickable reparents its children, so parent won't do.
    property real goal: 0

    target: null
    acceptedDevices: PointerDevice.Mouse | PointerDevice.TouchPad

    function clamped(position) {
        const low = horizontal ? view.originX : view.originY;
        const size = horizontal ? view.contentWidth - view.width : view.contentHeight - view.height;
        return Math.max(low, Math.min(low + Math.max(0, size), position));
    }

    onWheel: event => {
        const current = horizontal ? view.contentX : view.contentY;
        if (event.pixelDelta.y !== 0 || event.pixelDelta.x !== 0) {
            glide.stop();
            const delta = horizontal && event.pixelDelta.x !== 0 ? event.pixelDelta.x : event.pixelDelta.y;
            view[horizontal ? "contentX" : "contentY"] = clamped(current - delta);
            return;
        }
        const notches = (horizontal && event.angleDelta.x !== 0 ? event.angleDelta.x : event.angleDelta.y) / 120;
        const from = glide.running ? goal : current;
        goal = clamped(from - notches * 20 * Qt.styleHints.wheelScrollLines);
        glide.to = goal;
        glide.restart();
    }

    property NumberAnimation glide: NumberAnimation {
        target: handler.view
        property: handler.horizontal ? "contentX" : "contentY"
        duration: Theme.fastEffects
        easing.type: Easing.OutCubic
    }
}
