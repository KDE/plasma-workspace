/*
    SPDX-FileCopyrightText: 2019 Roman Gilg <subdiff@gmail.com>
    SPDX-FileCopyrightText: 2023 Méven Car <meven@kde.org>

    SPDX-License-Identifier: GPL-2.0-or-later
*/
import QtQuick
import QtQuick.Layouts
import QtQuick.Controls as QQC2

QQC2.Pane {
    id: pane
    
    signal screenSelected(string screenName)
    
    property var outputs
    property var selectedScreen
    
    readonly property int xOffset: (width - totalSize.width / relativeFactor) / 2;
    readonly property int yOffset: (height - totalSize.height / relativeFactor) / 2;
    
    readonly property rect totalSize: {
        let topleft_x = outputs[0].geometry.x;
        let topleft_y = outputs[0].geometry.y;
        let bottomRight_x = outputs[0].geometry.x + outputs[0].geometry.width;
        let bottomRight_y = outputs[0].geometry.y + outputs[0].geometry.height;
        
        for (let i = 1; i < outputs.length; ++i) {
            const out = outputs[i].geometry
            
            if (out.x < topleft_x) {
                topleft_x = out.x
            }
            if (out.y < topleft_y) {
                topleft_y = out.y
            }
            if (out.x + out.width > bottomRight_x) {
                bottomRight_x = out.x + out.width
            }
            if (out.y + out.height > bottomRight_y) {
                bottomRight_y = out.y + out.height
            }
        }
        return Qt.rect(topleft_x, topleft_y, bottomRight_x - topleft_x, bottomRight_y - topleft_y);
    }
    
    readonly property real relativeFactor: {
        const relativeSize = Qt.size(width === 0 ? 1 : totalSize.width / (0.8 * width),
                                     height === 0 ? 1 : totalSize.height / (0.8 * height));
            if (relativeSize.width > relativeSize.height) {
            // Available width smaller than height, optimize for width (we have
            // '>' because the available width, height is in the denominator).
            return relativeSize.width;
        } else {
            return relativeSize.height;
        }
    }   
    
    Repeater {
        model: outputs
        delegate: Output {
            relativeFactor: pane.relativeFactor
            xOffset: pane.xOffset
            yOffset: pane.yOffset
            screen: outputs[index]
            onScreenSelected: (screenName) => { pane.screenSelected(screenName) }
            isSelected: pane.selectedScreen ? outputs[index].name === pane.selectedScreen.name : false
        }
    }
}
