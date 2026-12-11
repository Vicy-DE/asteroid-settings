/*
 * Copyright (C) 2026 - Vicy-DE <maier_victor@web.de>
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program. If not, see <http://www.gnu.org/licenses/>.
 */

import QtQuick
import org.asteroid.controls

// Asks before handing the clock to the co-processor: AsteroidOS powers off
// and only a long press of the power button starts it again.
Item {
    id: root
    property int depth
    property var pop

    property bool failed: false

    Connections {
        target: secondDisplay
        function onTimepieceModeFailed() { root.failed = true }
    }

    Label {
        anchors {
            top: title.bottom
            bottom: confirmButton.top
            left: parent.left
            right: parent.right
            leftMargin: Dims.w(12)
            rightMargin: Dims.w(12)
        }
        font.pixelSize: Dims.l(6)
        horizontalAlignment: Text.AlignHCenter
        verticalAlignment: Text.AlignVCenter
        wrapMode: Text.Wrap
        text: secondDisplay.enteringTimepieceMode
              //% "Preparing timepiece mode. The watch powers off in a moment."
              ? qsTrId("id-timepiece-preparing")
              : secondDisplay.timepiecePrepared
              //% "The co-processor is set up for timepiece mode until the watch restarts. Restart the watch to use timepiece mode or the low-power AOD again."
              ? qsTrId("id-timepiece-restart")
              : root.failed
              //% "Timepiece mode could not be started."
              ? qsTrId("id-timepiece-failed")
              //% "AsteroidOS powers off and the watch only shows the time. Hold the power button to start AsteroidOS again."
              : qsTrId("id-timepiece-description")
    }

    IconButton {
        id: confirmButton
        iconName: "ios-checkmark-circle-outline"
        anchors {
            bottom: parent.bottom
            horizontalCenter: parent.horizontalCenter
            bottomMargin: Dims.iconButtonMargin
        }
        enabled: secondDisplay.hasTimepieceMode && !secondDisplay.enteringTimepieceMode
                 && !secondDisplay.timepiecePrepared
        opacity: enabled ? 1.0 : 0.4
        onClicked: {
            root.failed = false
            secondDisplay.enterTimepieceMode()
        }
    }

    PageHeader {
        id: title
        text: qsTrId("id-timepiece")
    }
}
