"""Release archives use explicit public resources and preserve previous outputs."""
import tarfile
import zipfile
import json
import pytest
from tools import assemble_release as release


def test_zip_uses_explicit_inputs_and_preserves_previous_archive_on_failure(tmp_path):
    game=tmp_path/'game.exe';game.write_bytes(b'game')
    (tmp_path/'private.sfc').write_bytes(b'private cartridge')
    (tmp_path/'quicksave.sav').write_bytes(b'private save')
    archive=tmp_path/'package.zip'
    release.archive_zip(archive,{'ISSDNative.exe':game},prefix='beta/',empty_dirs=('mods',))
    original=archive.read_bytes()
    with zipfile.ZipFile(archive) as package:
        assert package.testzip() is None
        assert set(package.namelist())=={'beta/mods/','beta/ISSDNative.exe'}
    with pytest.raises(FileNotFoundError):
        release.archive_zip(archive,{'ISSDNative.exe':tmp_path/'missing.exe'})
    assert archive.read_bytes()==original


def test_linux_archive_retains_executable_permissions_and_public_file_list(tmp_path):
    game=tmp_path/'game';game.write_bytes(b'linux game')
    deny=tmp_path/'deny.txt';deny.write_text('deny')
    archive=tmp_path/'linux.tar.gz'
    release.archive_tar(archive,{'ISSDNative':game,'aot_boot_deny.txt':deny},prefix='beta/')
    with tarfile.open(archive) as package:
        assert package.getnames()==['beta/ISSDNative','beta/aot_boot_deny.txt']
        assert package.getmember('beta/ISSDNative').mode==0o755
        assert package.getmember('beta/aot_boot_deny.txt').mode==0o644
        assert package.extractfile('beta/ISSDNative').read()==b'linux game'


@pytest.mark.parametrize('name',['../outside','/absolute','C:/absolute','mods/../../outside'])
def test_archive_rejects_unsafe_member_names(tmp_path,name):
    file=tmp_path/'resource';file.write_bytes(b'data')
    for archive in (release.archive_zip,release.archive_tar):
        with pytest.raises(ValueError):archive(tmp_path/'output', {name:file})


@pytest.mark.parametrize('version,code',[('0.5.0-beta.4',9),('0.5.0-beta.3',10)])
def test_android_metadata_rejects_stale_name_or_upgrade_code_before_packaging(tmp_path,version,code):
    (tmp_path/'output-metadata.json').write_text(json.dumps({'elements':[
        {'versionName':version,'versionCode':code,'outputFile':'app-release.apk'}]}))
    with pytest.raises(ValueError,match='Rebuild Android'):
        release.android_apk(tmp_path,'0.5.0-beta.4',10)


def test_ps5_assets_are_named_for_the_release_and_refuse_cartridge_or_save_data(tmp_path,monkeypatch):
    root=tmp_path/'repo'
    (root/'docs/releases').mkdir(parents=True);(root/'ps5').mkdir()
    (root/'docs/releases/v9.9.9-beta.1-ps5-experimental.md').write_text('notes')
    (root/'ps5/THIRD_PARTY_NOTICES.md').write_text('notices')
    monkeypatch.setattr(release,'ROOT',root)
    dist=tmp_path/'dist';dist.mkdir()
    (dist/'ISSDNative-PS5.pkg').write_bytes(b'pkg')
    with zipfile.ZipFile(dist/'PPSA19820.zip','w') as title:
        title.writestr('PPSA19820/eboot.bin',b'eboot')
        title.writestr('PPSA19820/assets/aot_boot_deny.txt',b'deny')
    packages,documents=release.ps5_assets(dist,'v9.9.9-beta.1')
    assert set(packages)=={'ISSDNative-v9.9.9-beta.1-ps5-experimental-PPSA19820.zip',
                           'ISSDNative-v9.9.9-beta.1-ps5-experimental.pkg'}
    assert set(documents)=={'PS5-EXPERIMENTAL-README.md','THIRD_PARTY_NOTICES.md'}
    assert all(path.is_file() for path in [*packages.values(),*documents.values()])
    assert documents['PS5-EXPERIMENTAL-README.md'].read_text()=='notes'
    with zipfile.ZipFile(dist/'PPSA19820.zip','a') as title:
        title.writestr('PPSA19820/assets/rom/isss_deluxe.sfc',b'cartridge')
    with pytest.raises(ValueError,match='cartridge or save data'):
        release.ps5_assets(dist,'v9.9.9-beta.1')
    (dist/'ISSDNative-PS5.pkg').unlink()
    with pytest.raises(FileNotFoundError):
        release.ps5_assets(dist,'v9.9.9-beta.1')
