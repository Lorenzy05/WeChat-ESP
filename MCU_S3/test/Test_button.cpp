#include <Arduino.h>
#include "button.h"

// 实例化按键管理器
ButtonManager myButtons;

void setup() {
    Serial.begin(115200);
    delay(1000);
    Serial.println("--- 模块化按键测试启动 ---");
    
    // 初始化按键
    myButtons.begin();
}

void loop() {
    // 更新按键状态
    myButtons.update();

    // 检查是否有按键被按下了
    int pressedKey = myButtons.getPressedButton();
    
    if (pressedKey != 0) {
        Serial.print("检测到按键: Button ");
        Serial.println(pressedKey);
    }

    // 这里可以加一点小延迟，防止 CPU 跑得太满（FreeRTOS 会处理，但习惯上给一点）
    delay(5); 
}