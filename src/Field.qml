import QtQuick
import QtQuick.Controls

// A line to write in. Its side is the language's, said outright: left to its
// words, the label over them is drawn on one side and its gap on the other.
TextField {
    horizontalAlignment: TextInput.AlignLeft
    font.pixelSize: 16 * theme.textScale
}
