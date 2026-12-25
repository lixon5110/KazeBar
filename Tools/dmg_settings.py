# Loaded by dmgbuild with -Dapp, -Darch and -Dlanguage.
import os
app = defines['app']
arch = defines['arch']
files = [app]
symlinks = {'Applications':'/Applications'}
format = 'UDZO'
filesystem = 'HFS+'
icon = os.path.join(app,'Contents','Resources','KazeBar.icns')
prefix = {'en': 'Install-en-', 'zh-Hans': 'Install-'}[defines['language']]
background = os.path.abspath('Resources/'+prefix+arch+'.png')
window_rect = ((230,190),(560,330))
icon_locations = {'KazeBar.app':(137,174),'Applications':(423,174)}
icon_size = 105
text_size = 13
show_icon_preview = False
show_status_bar = False
show_tab_view = False
show_toolbar = False
show_pathbar = False
show_sidebar = False
sidebar_width = 0
default_view = 'icon-view'
