#!/usr/bin/env python3
import os
import sys
import subprocess
import socket
import time

def scan_adb_devices():
    print("[*] ADB Cihazları taranıyor...")
    res = subprocess.run(["adb", "devices"], capture_output=True, text=True)
    lines = res.stdout.strip().split('\n')[1:]
    devices = [line.split()[0] for line in lines if line.strip() and 'device' in line]
    return devices

def main():
    print("========================================================")
    print("      MOTOROLA SCRCPY OTOMATİK BAĞLANTI YARDIMCISI     ")
    print("========================================================\n")
    
    devices = scan_adb_devices()
    if devices:
        print(f"[+] Cihaz Bulundu: {devices[0]}")
        print("[+] scrcpy başlatılıyor...")
        subprocess.run(["scrcpy"])
        return

    print("[-] Henüz bağlı bir ADB cihazı tespit edilemedi.\n")
    print("Lütfen şu iki kolay adımdan birini yapın:")
    print("1) Telefonu USB ile 1 defa bilgisayara bağlayın.")
    print("2) Telefondan 'USB Hata Ayıklamaya İzin Ver' basın.\n")
    
    input("USB kablosunu taktıktan sonra ENTER tuşuna basın...")
    
    # Switch to Wireless TCP/IP mode automatically
    print("[*] ADB Kablosuz Moda geçiriliyor (adb tcpip 5555)...")
    subprocess.run(["adb", "tcpip", "5555"])
    time.sleep(2)
    
    print("\n[+] BAŞARILI! USB Kablosunu ŞİMDİ ÇIKARABİLİRSİNİZ.")
    print("[*] Kablosuz scrcpy başlatılıyor...")
    time.sleep(1)
    
    devices = scan_adb_devices()
    if devices:
        subprocess.run(["scrcpy"])
    else:
        print("[!] İpucu: Telefonunuzun Ayarlar -> Wi-Fi kısmındaki IP adresini yazın.")
        phone_ip = input("Telefon IP Adresi (Örn: 192.168.1.50): ").strip()
        if phone_ip:
            subprocess.run(["adb", "connect", f"{phone_ip}:5555"])
            subprocess.run(["scrcpy"])

if __name__ == "__main__":
    main()
