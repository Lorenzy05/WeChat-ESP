#include "button.h"

ButtonManager::ButtonManager() {
    // 初始化状态数组
    for (int i = 0; i < NUM_BUTTONS; i++) {
        lastState[i] = HIGH;
        currentPressed[i] = false;
    }
}

void ButtonManager::begin() {
    for (int i = 0; i < NUM_BUTTONS; i++) {
        // 开启内部上拉
        pinMode(pinArray[i], INPUT_PULLUP);
    }
}

void ButtonManager::update() {
    for (int i = 0; i < NUM_BUTTONS; i++) {
        int reading = digitalRead(pinArray[i]);
        
        // 如果状态改变了
        if (reading != lastState[i]) {
            // 简单的消抖（这里用 delay 10ms 作为示例，实际复杂项目可用 millis() 记录时间）
            delay(10); 
            reading = digitalRead(pinArray[i]); // 再次读取

            if (reading != lastState[i]) {
                lastState[i] = reading;
                // 如果是低电平（被按下）
                if (reading == LOW) {
                    currentPressed[i] = true; // 标记为刚按下
                } else {
                    currentPressed[i] = false;
                }
            }
        }
    }
}

bool ButtonManager::isPressed(int index) {
    // 注意：index 是 0-3，对应数组。外部调用传 0 就是第 1 个键。
    if (index >= 0 && index < NUM_BUTTONS) {
        return currentPressed[index];
    }
    return false;
}

int ButtonManager::getPressedButton() {
    for (int i = 0; i < NUM_BUTTONS; i++) {
        if (currentPressed[i]) {
            // 消费掉这个按键事件，防止一直触发
            currentPressed[i] = false; 
            return i + 1; // 返回 1, 2, 3, 4
        }
    }
    return 0; // 没按键
}