#!/usr/bin/env python3
import sys
import qrcode

def main():
    print("========================================================")
    print("     ANDROID KABLOSUZ ADB EŞLEŞTİRME QR KODU OLUŞTURUCU  ")
    print("========================================================\n")
    
    passcode = input("Telefondaki 6 Haneli Eşleşme Kodunu Girin (Örn: 123456): ").strip()
    if not passcode:
        passcode = "123456"
        
    name = "WDGWatch_PC"
    qr_payload = f"WIFI:T:ADB;S:{name};P:{passcode};;"
    
    print(f"\n[+] Oluşturulan Android ADB Payload: {qr_payload}\n")
    
    qr = qrcode.QRCode(version=1, box_size=2, border=2)
    qr.add_data(qr_payload)
    qr.make(fit=True)
    
    print("Telefonda Ayarlar -> Kablosuz Hata Ayıklama -> 'QR Kodu ile Cihaz Eşleştir' basıp şu QR kodunu taratın:\n")
    qr.print_ascii(invert=True)
    
    img = qrcode.make(qr_payload)
    img.save("/home/sacriphanius/Masaüstü/xiaozhieyes/WDGWatch/adb_pair_qr.png")
    print("\n[+] QR Kodu kaydedildi: /home/sacriphanius/Masaüstü/xiaozhieyes/WDGWatch/adb_pair_qr.png")

if __name__ == "__main__":
    main()
