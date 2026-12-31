#!/bin/sh
# Baut ein signiertes APT-Repo: build-repo.sh <ordner-mit-debs> <zielordner>
# Der private GPG-Schluessel (ohne Passphrase) muss importiert sein.
set -eu
src=$(realpath "$1")
mkdir -p "$2"
cd "$2"
mkdir -p pool/main
cp "$src"/*.deb pool/main/
for arch in amd64 arm64; do
    dir=dists/stable/main/binary-$arch
    mkdir -p "$dir"
    apt-ftparchive --arch "$arch" packages pool/main > "$dir/Packages"
    gzip -9kf "$dir/Packages"
done
apt-ftparchive \
    -o APT::FTPArchive::Release::Origin=fling \
    -o APT::FTPArchive::Release::Suite=stable \
    -o APT::FTPArchive::Release::Codename=stable \
    -o APT::FTPArchive::Release::Components=main \
    -o "APT::FTPArchive::Release::Architectures=amd64 arm64" \
    release dists/stable > Release.tmp
mv Release.tmp dists/stable/Release
gpg --batch --yes --clearsign -o dists/stable/InRelease dists/stable/Release
gpg --batch --yes -abs -o dists/stable/Release.gpg dists/stable/Release
gpg --armor --export > fling.asc
