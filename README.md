<div align="center">
  <img src="KTDelAD.ico"  width="200"/>
  <h1 align="center">KakaoTalkDelAD</h1>
  <h4 align="center">1회 실행형 카카오톡 광고 제거</h4>
</div>

<div align="center">
  <a href="https://github.com/HiSkyZen/KakaoTalkDelAD"><img src="https://img.shields.io/github/stars/hiskyzen/kakaotalkdelad.svg?logo=github&style=for-the-badge" alt="GitHub stars"></a>
  <a href="https://github.com/HiSkyZen/KakaoTalkDelAD/releases/latest"><img src="https://img.shields.io/github/downloads/hiskyzen/kakaotalkdelad/total.svg?style=for-the-badge&logo=github" alt="GitHub Releases"></a>
</div>

## 🖥️ 설명

![KakaoTalkDelAD](https://raw.githubusercontent.com/HiSkyZen/KakaoTalkDelAD/main/Docs/KakaoTalkDelAD.png)

**KakaoTalkDelAD** 카카오톡 광고 제거 프로그램. 레거시부는 blurfx님의 코드를 참고해서 만들었습니다. https://github.com/blurfx/KakaoTalkAdBlock

메인창 광고만 제거됩니다.
메인창 크기를 조정하면 광고 블럭이 다시 생깁니다. 다시 실행 해주시면 사라집니다.

Qt6 기반 신버전(`KakaoTalkUI.exe`)도 지원합니다. 기존 카카오톡과 동일하게 작동합니다. 해당 버전 지원을 위해 임시파일로 DLL을 생성하고 사용 후 지웁니다. 이 과정에서 동작의 유사성으로 인해 보안 프로그램의 오탐이 있을 수 있으나 코드를 직접 혹은 AI에게 분석시켜 보시면 별 기능 없다는 것을 아실겁니다...

---

## ✨ 주요 특징

- 🔍 관리자 권한 없이도 작동
- 📐 가볍고 간단한 무설치 프로그램
- ✅ 1회 실행 후 종료 (백그라운드 미상주)

---

## 시스템 요구 사항
 * Windows 10 또는 Windows 11

---

## 🔧 빌드
### 요구 사항
 * Windows SDK (최신 버전 권장)
 * Visual Studio 2022 / 2026
 * C++17 지원

### 빌드
KakaoTalkDelAD.sln을 Visual Studio 2022에서 열고 Release x64 또는 Debug x64 구성으로 솔루션을 빌드하세요.

---
