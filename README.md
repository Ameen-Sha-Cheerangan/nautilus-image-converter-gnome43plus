# Nautilus Image Converter (Classic)

> **This is the Classic version, with a small, separate dialog for each task.** There is also a [main version](https://github.com/Ameen-Sha-Cheerangan/nautilus-image-converter-gnome43plus), which combines everything in one window and adds live preview, cropping and profiles. We recommend that one for most people.

The **Nautilus-Image-Converter** extension allows you to resize, rotate, and convert images between formats directly from the right-click context menu in the Nautilus (GNOME Files) file manager.

This repository is an enhanced fork of the original extension, featuring new improvements to make image manipulation even easier for modern workflows.

## ✨ New in this Fork

* **🔄 Convert Image Format:** Convert images between **WebP, PNG, JPEG, AVIF, GIF, and PDF** formats with a single right-click. Optionally append a suffix to the new filename or move the original to the trash after conversion. Animations are kept between GIF and WebP, and all pages of a TIFF are kept in a PDF.
* **📄 Combine to PDF:** Easily select multiple images and combine them into a single, smartly-named PDF document (`image1_to_image3.pdf`).
* **📦 Target File Size Compression/Upscaling:** Adjust images to match a specific target file size (e.g., 500KB, 2MB). Compresses larger files down by adjusting quality only (resolution is never downscaled), and optionally pads smaller files up with dummy bytes to hit the exact target — perfect for web uploads, email attachments, or portals with strict size limits. Uses `jpegoptim` for JPEG and `pngquant` for PNG when available, with ImageMagick as a fallback.
* **🛡️ Safe Saving:** Other files are never overwritten: if a name is taken, the result is saved as `photo (1).webp`.
* **📏 SI-Aligned Size Units:** Target size units use decimal base-1000 (KB/MB), matching GNOME/Nautilus file size display conventions.
* **🎨 Modern GTK4 Widgets:** All dropdowns upgraded from legacy `GtkComboBoxText` to native `GtkDropDown`, fixing focus-stealing issues and aligning with modern GTK4 design.

## Core Features (from Original Project)

All the original features of the `nautilus-image-converter` are fully intact:

* **Resize by Scale:** Scale images by a percentage (e.g., 50%).
* **Resize by Custom Size:** Set a specific pixel width and height.
* **Rotate Images:** Rotate 90°, 180°, or by a custom angle.
* **In-Place or New File:** Choose to overwrite your original images or create new copies (e.g., `image.resized.jpg`).

<img src="images/SS3.png" width="29%"> <img src="images/SS1.png" width="69%">
<br/>
<img src="images/SS2.png" width="49%"> <img src="images/SS4.png" width="49%">


## 📥 Installation

To build and install the extension from source, run the following commands:

```bash
# 1. Install dependencies (Ubuntu/Debian example)
sudo apt install libgtk-4-dev libnautilus-extension4 libnautilus-extension-dev gettext jpegoptim meson ninja-build imagemagick pngquant

# 2. Clone this repository
git clone -b classic https://github.com/Ameen-Sha-Cheerangan/nautilus-image-converter-gnome43plus.git nautilus-image-converter-classic
cd nautilus-image-converter-classic

# 3. Build the project
meson build
ninja -C build

# 4. Install
sudo ninja install -C build
```

**Important:** Once installed, you must completely restart Nautilus to see the extension in your context menu:
```bash
nautilus -q
```

## 🗑️ Uninstallation

Go to the `nautilus-image-converter-classic` folder where you built the project:

```bash
cd nautilus-image-converter-classic
sudo ninja uninstall -C build
```

## 🕰️ Older GNOME Versions (GNOME < 43)

Are you using an older version of GNOME (e.g., Ubuntu 22.04 or earlier)? This repository requires GNOME 43+ and GTK4.

For older systems, please use the **[Legacy Version](https://github.com/Ameen-Sha-Cheerangan/nautilus-image-converter-legacy)** which includes the Target File Size feature, but some features might be missing (note: Format Conversion is only available in this GTK4 version).

## 🤝 Contributing

Patches, bug reports, and feature requests are always welcome! Feel free to open an Issue or a Pull Request on this repository.

## ⭐ Show Your Support

If you found this extension helpful, please consider giving this repository a star on GitHub! It helps others find the project.



## ☕ Support the developer

If this tool helped you, consider supporting its development!

### 🌐 International
You can support me instantly via **Ko-fi**.

<a href="https://ko-fi.com/ameen_sha" target="_blank">
  <img src="https://storage.ko-fi.com/cdn/brandasset/kofi_button_blue.png" alt="Buy Me a Coffee at ko-fi.com" height="36" />
</a>

### 🇮🇳 India (UPI)
You can support directly via any UPI app (GPay, PhonePe, Paytm) using the QR code or ID below:
<details>
  <summary>View UPI payment options</summary>
<div align="center">
  <img src="https://raw.githubusercontent.com/Ameen-Sha-Cheerangan/.github/main/assets/upi-qr.jpg" alt="UPI QR Code" width="220"/>
  <br/>
  <b>UPI ID:</b> <code>ameenshahcheerangan-1@okicici</code>
</div>
</details>

<br/>

> **📱 Viewing on mobile?** 
> * **Direct Link:** [Click here to open your UPI app](https://upi.pe/ameenshahcheerangan-1@okicici?pn=Ameen+Sha+C)
> * **Manual Scan:** Take a screenshot of the QR code above and upload it directly inside your UPI app (GPay, PhonePe, Paytm, etc.).

## 📜 Credits & Acknowledgments

This project is a fork of [Corey Berla's repository](https://gitlab.gnome.org/coreyberla/nautilus-image-converter), which ported the original extension created by **Jürg Billeter** ([GNOME Archive](https://gitlab.gnome.org/Archive/nautilus-image-converter)) to GTK4 and Meson.
