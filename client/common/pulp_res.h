// Resource IDs (launcher dialogs, engine splash).
#define IDD_SETUP        101
#define IDC_FLDIR        1001
#define IDC_BROWSE       1002
#define IDC_NAME         1003
#define IDC_FLINFO       1004

// Launcher main window: join or host
#define IDD_MAIN         102
#define IDC_M_NAME       1101
#define IDC_M_FLINFO     1102
#define IDC_M_CHANGEFL   1103
#define IDC_M_OPENFL     1104
#define IDC_M_BACKUP     1105      // project backups on / off
#define IDC_M_BACKUPMIN  1106      //   every N minutes
#define IDC_M_PROJECTS   1107      // open the projects folder (song folders, their backups)
#define IDC_M_CRASHES    1108      // open the crash reports folder
#define IDC_M_PROJDIR    1109      // pick another projects folder
#define IDC_M_SHARED     1116      // open the shared folder
#define IDC_M_SONG       1115      // song name for an untitled project (optional)
#define IDC_M_AUTOATTACH 1117      // attach to a running FL by itself / let me pick the FL process
#define IDC_M_CLEARCACHE 1118      // delete Pulp's caches (asks first; not while FL runs or hosting)
#define IDC_M_SETTINGS   1119      // the Settings dialog (what the main window doesn't need every day)
#define IDD_SETTINGS     106       // Pulp's settings: FL, projects, troubleshooting
#define IDD_PICKFL       103       // pick the FL process (auto-attach off)
#define IDD_ROOMS        104       // a dedicated server's rooms: browse, join, create
#define IDC_P_LIST       1140
#define IDC_J_ROOMS      1141
#define IDC_R_INFO       1142
#define IDC_R_LIST       1143
#define IDC_R_NAME       1144
#define IDC_R_PW         1145
#define IDC_R_REFRESH    1146
#define IDC_R_MERGE      1147      // new room: merge notes two people edit at once
#define IDC_H_MERGE      1148      // hosted session: the same
#define IDC_H_OPTIONS    1149      // the Host options dialog (UPnP, max people, leader controls, merge)
#define IDD_HOSTOPTS     107
#define IDC_HO_INFO      1171
#define IDC_J_URL        1110
#define IDC_J_PW         1111
#define IDC_J_REMEMBER   1112
#define IDC_J_JOIN       1113
#define IDC_H_PORT       1120
#define IDC_H_PW         1121
#define IDC_H_UPNP       1122
#define IDC_H_ALSOFL     1123
#define IDC_H_START      1124
#define IDC_H_STATUS     1125
#define IDC_H_SHARE      1126
#define IDC_H_COPY       1127
#define IDC_H_MAXPEOPLE  1129      // people per session (the built-in host), pulp.ini host_max_people
#define IDC_H_LEADERCTL  1128      // the session leader may use the people controls too (hosting without FL here)
#define IDC_PL_LIST      1150      // people in the session (host controls)
#define IDC_PL_HOST      1151      //   (its right-click menu) make the selected person the session leader (asks first)
#define IDC_PL_SYNC      1152      //   sync-only on / off
#define IDC_PL_KICK      1153      //   remove them (asks first) / let a removed person back in
#define IDC_PL_INFO      1154      //   who may use the menu
#define IDC_PL_BANIP     1155      //   remove them and ban their IP address (asks first)
#define IDC_S_STATUS     1130      // session: the status FL reports (connection, people, transfers)
#define IDC_S_LOG        1131      //          the log (FL's and the host's)
#define IDC_S_DETAIL     1133      //          the detailed log on / off
#define IDC_S_EXPORT     1134      //          save the logs as a zip to send
#define IDC_S_CURSORS    1135      //          the others' mouse arrows shown / not
#define IDC_S_RESYNC     1136      //          load the session leader's project again (asks first)
#define IDC_S_SYNCOPTS   1137      //          the Sync options panel
#define IDC_S_DISCORD    1138      //          the Discord status on / off
#define IDC_S_DCSONG     1139      //            ...with the song's name and tempo
#define IDD_SYNC         105       // Sync options: what syncs, what stays on this FL
#define IDC_SY_INFO      1160
#define IDC_SY_MV        1161      //   main volume: for the session (the leader's) / on my FL
#define IDC_SY_MV_ME     1162
#define IDC_SY_SOLO      1163      //   solo
#define IDC_SY_SOLO_ME   1164
#define IDC_SY_VIEW      1165      //   follow the leader's pattern and arrangement
#define IDC_SY_VIEW_ME   1166
#define IDC_SY_MIX       1167      //   mixer tracks kept on this FL only
#define IDC_SY_CH        1168      //   channels kept on this FL only
#define IDC_SY_REFRESH   1169
#define IDC_SY_LOCK      1170      //   seconds a plugin stays ours after our last change

// Engine: Pulp's startup splash (shown instead of FL's Title.png, only in Pulp's FL)
#define IDR_SPLASH       301
