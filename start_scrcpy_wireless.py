#!/usr/bin/env python3
import os
import sys
import socket
import subprocess
import qrcode

def get_local_ip():
    try:
        s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
        s.connect(("8.8.8.8", 80))
        ip = s.getsockname()[0]
        s.close()
        return ip
    except Exception:
        return "192.168.1.135"

def main():
    pc_ip = get_local_ip()
    port = 5555
    adb_target = f"{pc_ip}:{port}"

    print(f"\n========================================================")
    print(f"       SCRCPY KABLOSUZ BAĞLANTI & QR KODU OLUŞTURUCU     ")
    print(f"========================================================\n")
    print(f" Bilgisayar IP Adresi: {pc_ip}")
    print(f" ADB Portu: {port}\n")

    # Generate QR Code string for Android Wireless ADB / Connection
    qr_data = f"adb connect {adb_target}"
    
    qr = qrcode.QRCode(version=1, box_size=2, border=2)
    qr.add_data(qr_data)
    qr.make(fit=True)

    print(" Telefonunuzla Aşağıdaki QR Kodu Taratın veya ADB Komutunu Kullanın:\n")
    qr.print_ascii(invert=True)
    print(f"\n Komut Metni: {qr_data}\n")

    img = qrcode.make(qr_data)
    img_path = "/home/sacriphanius/Masaüstü/xiaozhieyes/WDGWatch/scrcpy_qr.png"
    img.save(img_path)
    print(f" QR Kodu Görseli Kaydedildi: {img_path}\n")

    print("--------------------------------------------------------")
    print(" KABLOSUZ BAĞLANTI ADIMLARI:")
    print("--------------------------------------------------------")
    print(" 1. Telefonunuzun ve Bilgisayarınızın aynı Wi-Fi ağında olduğundan emin olun.")
    print(" 2. Telefonda Ayarlar -> Geliştirici Seçenekleri -> Kablosuz Hata Ayıklama (Wireless Debugging) açın.")
    print("    Veya 1 defalık USB kablosu takıp şu komutla Wi-Fi moduna geçirin:")
    print("    adb tcpip 5555")
    print(" 3. Ardından telefonunuzun IP adresine bağlanıp scrcpy başlatın:")
    print("    adb connect <TELEFON_IP_ADRESİ>:5555")
    print("    scrcpy\n")

if __name__ == "__main__":
    main()
