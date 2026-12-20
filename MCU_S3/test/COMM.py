import serial
import serial.tools.list_ports
import threading
import time
import sys

def select_serial_port():
    ports = list(serial.tools.list_ports.comports())
    print("\n=== 可用串口 ===")
    for idx, p in enumerate(ports):
        print(f"[{idx + 1}] {p.device} - {p.description}")
    choice = input(f"\n选择 Pico 串口 (1-{len(ports)}) [默认 1]: ").strip()
    return ports[int(choice) - 1].device if choice.isdigit() else ports[0].device

def receive_thread(ser):
    print("\n[系统] 监听线程已启动...")
    while True:
        try:
            if ser.in_waiting > 0:
                # 读取一行并解码
                line = ser.readline().decode('utf-8', errors='ignore').strip()
                if line:
                    print(f"\r[收到] -> {line}")
                    print("发送 -> ", end="", flush=True) # 重新打印提示符
        except Exception:
            break

def main():
    port = select_serial_port()
    print(f"正在连接 {port}...")
    try:
        # 纯净打开，绝不碰 dtr/rts
        ser = serial.Serial(port, 115200, timeout=0.1)
    except Exception as e:
        print(f"[连接失败] {e}")
        return

    threading.Thread(target=receive_thread, args=(ser,), daemon=True).start()

    print("[系统] 准备就绪。输入文字回车即可发送。输入 exit 退出。")
    while True:
        try:
            cmd = input("发送 -> ")
            if cmd.lower() == 'exit':
                break
            if cmd:
                ser.write((cmd + "\r\n").encode('utf-8'))
        except KeyboardInterrupt:
            break
    ser.close()

if __name__ == "__main__":
    main()