# Workflows del upstream (desactivados)

GitHub solo ejecuta los workflows que están en `.github/workflows/`. Estos 109
archivos son los del upstream de RetroArch, movidos aquí para que no corran en
el fork.

El único workflow activo es `.github/workflows/twinpad-package.yml`, que
compila RetroArch con Twinpad y empaqueta AppImage y Flatpak.

## Reactivar uno

```bash
git mv .github/workflows-disabled/Linux.yml .github/workflows/Linux.yml
```

Los scripts que usaban (`apt-install.sh`, `use-lld.sh`, etc.) siguen en
`.github/workflows/scripts/`.
