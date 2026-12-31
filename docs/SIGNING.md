# Signing the Mac version

The disk images in the releases carry an ad-hoc signature. The app is complete and not reported as damaged, but Apple does not know who made it. So macOS stops the first start, and the user has to allow it once in **System Settings → Privacy & Security → Open Anyway**. There is no free way around this; it is how macOS protects its users.

With a membership in the Apple Developer Program (99 US dollars a year) the app can be signed and notarized. Then it opens with a normal double-click on every Mac.

You need, on a Mac with the Xcode command line tools:

1. a *Developer ID Application* certificate in your keychain (Xcode → Settings → Accounts → Manage Certificates)
2. an app-specific password for your Apple ID (<https://account.apple.com>), stored once under a name of your choice:

```
xcrun notarytool store-credentials darkfront --apple-id YOUR@APPLE.ID --team-id YOURTEAMID
```

Then run this for each of the two disk images:

```
packaging/macos/sign-and-notarize.sh "Developer ID Application: Your Name (YOURTEAMID)" darkfront DarkFront-HD-1.3.0-macOS-Apple-Silicon.dmg
```

The script copies the app out of the image, signs it, makes a new image, sends it to Apple, waits for the answer and staples the ticket to the image. Your password stays in your keychain; the script does not see it.

After signing, the checksums change. Make `SHA256SUMS.txt` again:

```
shasum -a 256 DarkFront-HD-* > SHA256SUMS.txt
```

## Windows

The setup program has no signature either, so Windows SmartScreen asks before the first start. A code signing certificate from a certificate authority removes the question after some time. If you have one, sign `DarkFrontHD.exe` before building the setup program, and then the setup program itself, with `signtool`.
