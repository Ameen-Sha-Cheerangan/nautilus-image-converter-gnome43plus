# Nautilus Image Converter (Enhanced)

The **Nautilus-Image-Converter** extension allows you to resize, rotate, and convert images between formats directly from the right-click context menu in the Nautilus (GNOME Files) file manager.

This repository is an enhanced fork of the original extension, featuring new improvements to make image manipulation even easier for modern workflows.

## ✨ Features

Right-click one or more images and choose **Resize/convert image…**. A single window lets you:

* **🗂️ Use profiles:** start with *Keep original*, which changes only what you ask for, pick another ready-made profile — *Web* (WebP, fit in 1280×960), *Email*, *Social media*, *Thumbnail*, *Under 1 MB*, *Lossless PNG* — or tweak the settings and save them back to the profile, or as a new one. Profiles are stored in `~/.config/nautilus-image-converter/profiles.ini`.
* **📏 Resize:** keep the original size, scale by a percentage, fit within a box (optionally never enlarging), or get an exact size (the edges are trimmed, so the image is never stretched).
* **🔄 Convert & compress:** keep the format or convert to **JPEG, PNG, WebP, AVIF, GIF or PDF**, set the quality, strip metadata, and optionally cap the file size (JPEG and WebP). Animations are kept between GIF and WebP.
* **✂️ Crop & rotate visually:** drag a crop rectangle (free or locked to a ratio), rotate by 90°, flip, and straighten with a slider. Straightening automatically crops away the empty corners.
* **👁️ Live preview:** see the actual result — dimensions, file size and the change compared with the original — before converting anything. Switch to *Actual size* to inspect compression artefacts.
* **📄 Combine to PDF:** select several images and combine them into a single PDF (`image1_to_image3.pdf`). All pages of a TIFF are included.
* **💾 Output:** write a new file with a suffix (e.g. `photo-web.webp`), or replace the original. When the format changes, the original is moved to the trash. Other files are never overwritten: if a name is taken, the result is saved as `photo (1).webp`.

With several images selected, you can browse through them in the preview; the crop and rotation apply to all of them (the crop is relative to each image's size).

<img src="images/cropresize.png" alt="Crop and rotate view, with the resize and format settings" width="100%">

<img src="images/preview.png" alt="Preview of the result, showing its size compared with the original" width="100%">

## 🔀 Which version should I install?

| Version | What you get |
|---|---|
| **Main (0.6.0)**, recommended | Everything in one window, plus live preview, cropping and profiles |
| **Classic (0.5.1)** | A small, separate dialog for each task: resize, rotate, convert |

We recommend **Main** for most people: you see the result and its file size before you save, and can resize, crop, rotate and convert in one go.

**Classic** is a good choice if you like quick, simple dialogs. It can also pad a file up to an exact size and reduce PNG images towards a target file size.

<details>
<summary><b>See what Classic offers (features and screenshots)</b></summary>

<br/>

Classic adds three entries to the right-click menu, each with its own small dialog:

* **📏 Resize Images:** pick a common size, scale by a percentage, or set a width and height in pixels.
* **📦 Target file size** (in the resize dialog): reduce a JPEG or PNG towards a size such as 500 KB by lowering its quality, not its resolution. Smaller files can be padded up to the exact size, for upload forms with strict limits.
* **🔄 Rotate Images:** rotate by 90°, 180° or any custom angle.
* **🗂️ Convert Format:** convert between JPEG, PNG, WebP, AVIF, GIF and PDF, or combine several images into one PDF. Animations are kept between GIF and WebP.
* **💾 Output:** save a new file with a suffix, or resize and rotate in place. When converting, you can move the original to the trash. Other files are never overwritten.

**Right-click menu**

<img src="images/SS3.png" alt="Right-click menu with the Resize Images, Rotate Images and Convert Format entries" width="250">

**Resize**

<img src="images/SS1.png" alt="Classic resize dialog, with the target file size option" width="500">

**Rotate**

<img src="images/SS2.png" alt="Classic rotate dialog" width="500">

To install it, follow the [Classic version](#classic-version) steps below. The code is in the [`classic` branch](https://github.com/Ameen-Sha-Cheerangan/nautilus-image-converter-gnome43plus/tree/classic).

</details>

Only one version can be installed at a time. Installing one replaces the other, so you can switch whenever you like.

## 📥 Installation

### Main version (recommended)

To build and install the extension from source, run the following commands:

```bash
# 1. Install dependencies (Ubuntu/Debian example)
sudo apt install libgtk-4-dev libnautilus-extension4 libnautilus-extension-dev gettext meson ninja-build imagemagick

# 2. Clone this repository
git clone https://github.com/Ameen-Sha-Cheerangan/nautilus-image-converter-gnome43plus.git
cd nautilus-image-converter-gnome43plus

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

### Arch Linux

This builds a normal package of the main version, using the [`PKGBUILD`](packaging/arch/PKGBUILD) in this repository. It isn't in the AUR yet.

```bash
sudo pacman -S --needed base-devel
mkdir nautilus-image-converter-arch
cd nautilus-image-converter-arch
curl -O https://raw.githubusercontent.com/Ameen-Sha-Cheerangan/nautilus-image-converter-gnome43plus/main/packaging/arch/PKGBUILD
makepkg -si
nautilus -q
```

It replaces the official `nautilus-image-converter` package if you have it; `pacman` asks you first. To update later, download the new `PKGBUILD` and run `makepkg -si` again.

### Classic version

Install the dependencies from step 1 above, plus the tools Classic uses for target file sizes, then:

```bash
sudo apt install jpegoptim pngquant
git clone -b classic https://github.com/Ameen-Sha-Cheerangan/nautilus-image-converter-gnome43plus.git nautilus-image-converter-classic
cd nautilus-image-converter-classic
meson build
ninja -C build
sudo ninja install -C build
nautilus -q
```

## 🗑️ Uninstallation

Go to the folder where you built the project (`nautilus-image-converter-classic` for the Classic version):

```bash
cd nautilus-image-converter-gnome43plus
sudo ninja uninstall -C build
```

On Arch Linux, if you installed it with `makepkg`:

```bash
sudo pacman -R nautilus-image-converter-gnome43plus
```

## 🕰️ Older GNOME Versions (GNOME < 43)

Are you using an older version of GNOME (e.g., Ubuntu 22.04 or earlier)? This repository requires GNOME 43+ and GTK4.

For older systems, please use the **[Legacy Version](https://github.com/Ameen-Sha-Cheerangan/nautilus-image-converter-legacy)** which includes the Target File Size feature, but some features might be missing (note: Format Conversion is only available in this GTK4 version).

## 🤝 Contributing

Patches, bug reports, and feature requests are always welcome! Feel free to open an Issue or a Pull Request on this repository.

## ⭐ Show Your Support

If you found this extension helpful, please consider giving this repository a star on GitHub! It helps others find the project.



## ☕ Support the maintainer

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

The unified "Resize/convert image" window was created by [Séverin Lemaignan](https://github.com/severin-lemaignan).

This project is a fork of [Corey Berla's repository](https://gitlab.gnome.org/coreyberla/nautilus-image-converter), which ported the original extension created by **Jürg Billeter** ([GNOME Archive](https://gitlab.gnome.org/Archive/nautilus-image-converter)) to GTK4 and Meson.
