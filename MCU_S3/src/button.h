#ifndef BUTTON_H
#define BUTTON_H

#include <Arduino.h>

// 定义按键数量
#define NUM_BUTTONS 4

class ButtonManager {
public:
    // 构造函数
    ButtonManager();

    // 初始化引脚
    void begin();

    // 扫描按键（需要在 loop 中不断调用）
    void update();

    // 检查某个按键是否刚刚被按下（返回 true 表示按下了）
    bool isPressed(int index);

    // 获取当前被按下的键号（1-4，如果没按返回 0）
    int getPressedButton();

private:
    // 引脚分配
    const int pinArray[NUM_BUTTONS] = {1, 2, 4, 5}; 
    
    // 记录上一次的状态
    int lastState[NUM_BUTTONS];
    
    // 记录当前是否处于按下状态（用于边沿检测）
    bool currentPressed[NUM_BUTTONS];
};

#endif