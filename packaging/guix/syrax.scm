;; SPDX-License-Identifier: MIT
;; Syrax @VERSION@ from the release tarball:  guix package -f syrax.scm
;; The program is linked for a conventional glibc system, so it is patched to use Guix's loader and libraries.
(use-modules (guix packages)
             (guix download)
             (guix base16)
             (guix gexp)
             ((guix licenses) #:prefix license:)
             (guix build-system copy)
             (gnu packages base)
             (gnu packages elf)
             (gnu packages freedesktop)
             (gnu packages gcc)
             (gnu packages vulkan)
             (gnu packages xdisorg))

(package
  (name "syrax")
  (version "@VERSION@")
  (source (origin
            (method url-fetch)
            (uri (string-append "https://github.com/fus0g/syrax/releases/download/v" version
                                "/syrax-" version "-linux-x86_64.tar.xz"))
            (sha256 (base16-string->bytevector "@SHA256@"))))
  (build-system copy-build-system)
  (arguments
   (list
    #:strip-binaries? #f
    #:validate-runpath? #f
    #:install-plan #~'(("bin" "bin") ("lib" "lib") ("share" "share"))   ; the /gnu/store path tells Syrax that Guix updates it
    #:phases
    #~(modify-phases %standard-phases
        (add-after 'install 'patch-elf
          (lambda* (#:key inputs #:allow-other-keys)
            (let ((binary (string-append #$output "/bin/syrax")))
              (invoke "patchelf" "--set-interpreter"
                      (search-input-file inputs "/lib/ld-linux-x86-64.so.2") binary)
              (invoke "patchelf" "--set-rpath"
                      (string-join
                       (cons (string-append #$output "/lib/syrax")
                             (map (lambda (lib) (dirname (search-input-file inputs lib)))
                                  '("/lib/libc.so.6" "/lib/libvulkan.so.1"
                                    "/lib/libwayland-client.so.0" "/lib/libxkbcommon.so.0")))
                       ":")
                      binary)))))))
  (native-inputs (list patchelf))
  (inputs (list glibc `(,gcc "lib") vulkan-loader wayland libxkbcommon))
  (supported-systems '("x86_64-linux"))
  (synopsis "Offline LaTeX editor with live PDF preview")
  (description "An offline LaTeX editor for Linux with a live PDF preview, project search, git and a searchable LaTeX reference.")
  (home-page "https://github.com/fus0g/syrax")
  (license license:expat))
