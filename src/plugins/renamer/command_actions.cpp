// SPDX-FileCopyrightText: 2026 Elias Bachaalany
// SPDX-License-Identifier: GPL-2.0-or-later
#include "precomp.h"
#include "command_actions.h"
#include <cwchar>
extern CVarStrHelpMenuItem NewNameLowerHelpMenu[];
extern CVarStrHelpMenuItem NewNameUpperHelpMenu[];
extern CVarStrHelpMenuItem NewNameMixedHelpMenu[];
extern CVarStrHelpMenuItem NewNameStripDiaHelpMenu[];
extern CVarStrHelpMenuItem NewNameHelpMenu[];
extern CVarStrHelpMenuItem LiteralsHelpMenu[];
extern CVarStrHelpMenuItem AnyFromHelpMenu[];
extern CVarStrHelpMenuItem AnyButHelpMenu[];
extern CVarStrHelpMenuItem ZeroWidthAssertions[];
extern CVarStrHelpMenuItem IterationHelpMenu[];
extern CVarStrHelpMenuItem PositiveIterationHelpMenu[];
extern CVarStrHelpMenuItem RegExpHelpMenu[];
extern CVarStrHelpMenuItem ReplaceHelpMenu[];
namespace sally::renamer_actions
{
namespace
{
const Definition Entries[] = {
    {L"rename", L"rename.rename", 1, IDS_MENU_RENAME, nullptr, 0, false},
    {L"rename", L"rename.validate", 600, IDS_MENU_VALIDATE, nullptr, 0, false},
    {L"rename", L"rename.undo", 621, IDS_MENU_UNDO, nullptr, 0, false},
    {L"rename", L"rename.copy-list", 624, IDS_MENU_STORELIST, nullptr, 0, false},
    {L"rename", L"rename.paste-list", 625, IDS_MENU_LOADLIST, nullptr, 0, false},
    {L"rename", L"rename.edit-list", 626, IDS_MENU_EDITLIST, nullptr, 0, false},
    {L"rename", L"rename.filter", 601, IDS_MENU_FILTER, nullptr, 0, false},
    {L"rename", L"rename.sort-name", 602, IDS_MENU_SORTOLD, nullptr, 0, false},
    {L"rename", L"rename.sort-size", 604, IDS_MENU_SORTSIZE, nullptr, 0, false},
    {L"rename", L"rename.sort-time", 605, IDS_MENU_SORTTIME, nullptr, 0, false},
    {L"rename", L"rename.sort-path", 606, IDS_MENU_SORTPATH, nullptr, 0, false},
    {L"rename", L"rename.all-files", 617, IDS_MENU_ALLFILES, nullptr, 0, false},
    {L"rename", L"rename.renamed", 618, IDS_MENU_RENAMED, nullptr, 0, false},
    {L"rename", L"rename.not-renamed", 619, IDS_MENU_NOTRENAMED, nullptr, 0, false},
    {L"rename", L"rename.filenames", 607, IDS_MENU_FILENAMES, nullptr, 0, false},
    {L"rename", L"rename.relative-path", 608, IDS_MENU_RELATIVEPATH, nullptr, 0, false},
    {L"rename", L"rename.full-path", 609, IDS_MENU_FULLPATH, nullptr, 0, false},
    {L"rename", L"rename.remove-source-path", 620, IDS_MENU_REMOVESOURCEPATH, nullptr, 0, false},
    {L"rename", L"rename.last-options", 614, IDS_MENU_LAST, nullptr, 0, false},
    {L"rename", L"rename.reset", 611, IDS_MENU_RESET, nullptr, 0, false},
    {L"rename", L"rename.configuration", 627, IDS_MENU_ADVANCED, nullptr, 0, false},
    {L"rename", L"rename.help", 9, IDS_MENU_BATCHRENDLG, nullptr, 0, false},
    {L"rename", L"rename.regexp-help", 612, IDS_MENU_REGEXP, nullptr, 0, false},
    {L"rename", L"rename.insert-name.originalname", 30000, IDS_ACTION_SYNTAX_0, &NewNameHelpMenu[0], 106, true},
    {L"rename", L"rename.insert-name.drive", 30001, IDS_ACTION_SYNTAX_1, &NewNameHelpMenu[1], 106, true},
    {L"rename", L"rename.insert-name.path", 30002, IDS_ACTION_SYNTAX_2, &NewNameHelpMenu[2], 106, true},
    {L"rename", L"rename.insert-name.relativepath", 30003, IDS_ACTION_SYNTAX_3, &NewNameHelpMenu[3], 106, true},
    {L"rename", L"rename.insert-name.name", 30004, IDS_ACTION_SYNTAX_4, &NewNameHelpMenu[4], 106, true},
    {L"rename", L"rename.insert-name.namepart", 30005, IDS_ACTION_SYNTAX_5, &NewNameHelpMenu[5], 106, true},
    {L"rename", L"rename.insert-name.extpart", 30006, IDS_ACTION_SYNTAX_6, &NewNameHelpMenu[6], 106, true},
    {L"rename", L"rename.insert-name.cut", 30007, IDS_ACTION_SYNTAX_7, &NewNameHelpMenu[7], 106, true},
    {L"rename", L"rename.insert-name.lower.originalname", 30008, IDS_ACTION_SYNTAX_8, &NewNameLowerHelpMenu[0], 106, true},
    {L"rename", L"rename.insert-name.lower.drive", 30009, IDS_ACTION_SYNTAX_9, &NewNameLowerHelpMenu[1], 106, true},
    {L"rename", L"rename.insert-name.lower.path", 30010, IDS_ACTION_SYNTAX_10, &NewNameLowerHelpMenu[2], 106, true},
    {L"rename", L"rename.insert-name.lower.relativepath", 30011, IDS_ACTION_SYNTAX_11, &NewNameLowerHelpMenu[3], 106, true},
    {L"rename", L"rename.insert-name.lower.name", 30012, IDS_ACTION_SYNTAX_12, &NewNameLowerHelpMenu[4], 106, true},
    {L"rename", L"rename.insert-name.lower.namepart", 30013, IDS_ACTION_SYNTAX_13, &NewNameLowerHelpMenu[5], 106, true},
    {L"rename", L"rename.insert-name.lower.extpart", 30014, IDS_ACTION_SYNTAX_14, &NewNameLowerHelpMenu[6], 106, true},
    {L"rename", L"rename.insert-name.lower.cut", 30015, IDS_ACTION_SYNTAX_15, &NewNameLowerHelpMenu[7], 106, true},
    {L"rename", L"rename.insert-name.upper.originalname", 30016, IDS_ACTION_SYNTAX_16, &NewNameUpperHelpMenu[0], 106, true},
    {L"rename", L"rename.insert-name.upper.drive", 30017, IDS_ACTION_SYNTAX_17, &NewNameUpperHelpMenu[1], 106, true},
    {L"rename", L"rename.insert-name.upper.path", 30018, IDS_ACTION_SYNTAX_18, &NewNameUpperHelpMenu[2], 106, true},
    {L"rename", L"rename.insert-name.upper.relativepath", 30019, IDS_ACTION_SYNTAX_19, &NewNameUpperHelpMenu[3], 106, true},
    {L"rename", L"rename.insert-name.upper.name", 30020, IDS_ACTION_SYNTAX_20, &NewNameUpperHelpMenu[4], 106, true},
    {L"rename", L"rename.insert-name.upper.namepart", 30021, IDS_ACTION_SYNTAX_21, &NewNameUpperHelpMenu[5], 106, true},
    {L"rename", L"rename.insert-name.upper.extpart", 30022, IDS_ACTION_SYNTAX_22, &NewNameUpperHelpMenu[6], 106, true},
    {L"rename", L"rename.insert-name.upper.cut", 30023, IDS_ACTION_SYNTAX_23, &NewNameUpperHelpMenu[7], 106, true},
    {L"rename", L"rename.insert-name.mixed.originalname", 30024, IDS_ACTION_SYNTAX_24, &NewNameMixedHelpMenu[0], 106, true},
    {L"rename", L"rename.insert-name.mixed.drive", 30025, IDS_ACTION_SYNTAX_25, &NewNameMixedHelpMenu[1], 106, true},
    {L"rename", L"rename.insert-name.mixed.path", 30026, IDS_ACTION_SYNTAX_26, &NewNameMixedHelpMenu[2], 106, true},
    {L"rename", L"rename.insert-name.mixed.relativepath", 30027, IDS_ACTION_SYNTAX_27, &NewNameMixedHelpMenu[3], 106, true},
    {L"rename", L"rename.insert-name.mixed.name", 30028, IDS_ACTION_SYNTAX_28, &NewNameMixedHelpMenu[4], 106, true},
    {L"rename", L"rename.insert-name.mixed.namepart", 30029, IDS_ACTION_SYNTAX_29, &NewNameMixedHelpMenu[5], 106, true},
    {L"rename", L"rename.insert-name.mixed.extpart", 30030, IDS_ACTION_SYNTAX_30, &NewNameMixedHelpMenu[6], 106, true},
    {L"rename", L"rename.insert-name.mixed.cut", 30031, IDS_ACTION_SYNTAX_31, &NewNameMixedHelpMenu[7], 106, true},
    {L"rename", L"rename.insert-name.stripdia.originalname", 30032, IDS_ACTION_SYNTAX_32, &NewNameStripDiaHelpMenu[0], 106, true},
    {L"rename", L"rename.insert-name.stripdia.drive", 30033, IDS_ACTION_SYNTAX_33, &NewNameStripDiaHelpMenu[1], 106, true},
    {L"rename", L"rename.insert-name.stripdia.path", 30034, IDS_ACTION_SYNTAX_34, &NewNameStripDiaHelpMenu[2], 106, true},
    {L"rename", L"rename.insert-name.stripdia.relativepath", 30035, IDS_ACTION_SYNTAX_35, &NewNameStripDiaHelpMenu[3], 106, true},
    {L"rename", L"rename.insert-name.stripdia.name", 30036, IDS_ACTION_SYNTAX_36, &NewNameStripDiaHelpMenu[4], 106, true},
    {L"rename", L"rename.insert-name.stripdia.namepart", 30037, IDS_ACTION_SYNTAX_37, &NewNameStripDiaHelpMenu[5], 106, true},
    {L"rename", L"rename.insert-name.stripdia.extpart", 30038, IDS_ACTION_SYNTAX_38, &NewNameStripDiaHelpMenu[6], 106, true},
    {L"rename", L"rename.insert-name.stripdia.cut", 30039, IDS_ACTION_SYNTAX_39, &NewNameStripDiaHelpMenu[7], 106, true},
    {L"rename", L"rename.insert-name.size", 30040, IDS_ACTION_SYNTAX_40, &NewNameHelpMenu[14], 106, true},
    {L"rename", L"rename.insert-name.time", 30041, IDS_ACTION_SYNTAX_41, &NewNameHelpMenu[15], 106, true},
    {L"rename", L"rename.insert-name.date", 30042, IDS_ACTION_SYNTAX_42, &NewNameHelpMenu[16], 106, true},
    {L"rename", L"rename.insert-name.counter", 30043, IDS_ACTION_SYNTAX_43, &NewNameHelpMenu[17], 106, true},
    {L"rename", L"rename.insert-search.anychar", 30044, IDS_ACTION_SYNTAX_44, &RegExpHelpMenu[0], 108, false},
    {L"rename", L"rename.insert-search.anyfrom.posix-alpha", 30045, IDS_ACTION_SYNTAX_45, &AnyFromHelpMenu[0], 108, false},
    {L"rename", L"rename.insert-search.anyfrom.posix-alnum", 30046, IDS_ACTION_SYNTAX_46, &AnyFromHelpMenu[1], 108, false},
    {L"rename", L"rename.insert-search.anyfrom.posix-ascii", 30047, IDS_ACTION_SYNTAX_47, &AnyFromHelpMenu[2], 108, false},
    {L"rename", L"rename.insert-search.anyfrom.posix-cntrl", 30048, IDS_ACTION_SYNTAX_48, &AnyFromHelpMenu[3], 108, false},
    {L"rename", L"rename.insert-search.anyfrom.posix-digit", 30049, IDS_ACTION_SYNTAX_49, &AnyFromHelpMenu[4], 108, false},
    {L"rename", L"rename.insert-search.anyfrom.posix-graph", 30050, IDS_ACTION_SYNTAX_50, &AnyFromHelpMenu[5], 108, false},
    {L"rename", L"rename.insert-search.anyfrom.posix-lower", 30051, IDS_ACTION_SYNTAX_51, &AnyFromHelpMenu[6], 108, false},
    {L"rename", L"rename.insert-search.anyfrom.posix-print", 30052, IDS_ACTION_SYNTAX_52, &AnyFromHelpMenu[7], 108, false},
    {L"rename", L"rename.insert-search.anyfrom.posix-punct", 30053, IDS_ACTION_SYNTAX_53, &AnyFromHelpMenu[8], 108, false},
    {L"rename", L"rename.insert-search.anyfrom.posix-space", 30054, IDS_ACTION_SYNTAX_54, &AnyFromHelpMenu[9], 108, false},
    {L"rename", L"rename.insert-search.anyfrom.posix-upper", 30055, IDS_ACTION_SYNTAX_55, &AnyFromHelpMenu[10], 108, false},
    {L"rename", L"rename.insert-search.anyfrom.posix-word", 30056, IDS_ACTION_SYNTAX_56, &AnyFromHelpMenu[11], 108, false},
    {L"rename", L"rename.insert-search.anyfrom.posix-xdigit", 30057, IDS_ACTION_SYNTAX_57, &AnyFromHelpMenu[12], 108, false},
    {L"rename", L"rename.insert-search.anyfrom.defineset", 30058, IDS_ACTION_SYNTAX_58, &AnyFromHelpMenu[13], 108, false},
    {L"rename", L"rename.insert-search.anybut.posix-alpha", 30059, IDS_ACTION_SYNTAX_59, &AnyButHelpMenu[0], 108, false},
    {L"rename", L"rename.insert-search.anybut.posix-alnum", 30060, IDS_ACTION_SYNTAX_60, &AnyButHelpMenu[1], 108, false},
    {L"rename", L"rename.insert-search.anybut.posix-ascii", 30061, IDS_ACTION_SYNTAX_61, &AnyButHelpMenu[2], 108, false},
    {L"rename", L"rename.insert-search.anybut.posix-cntrl", 30062, IDS_ACTION_SYNTAX_62, &AnyButHelpMenu[3], 108, false},
    {L"rename", L"rename.insert-search.anybut.posix-digit", 30063, IDS_ACTION_SYNTAX_63, &AnyButHelpMenu[4], 108, false},
    {L"rename", L"rename.insert-search.anybut.posix-graph", 30064, IDS_ACTION_SYNTAX_64, &AnyButHelpMenu[5], 108, false},
    {L"rename", L"rename.insert-search.anybut.posix-lower", 30065, IDS_ACTION_SYNTAX_65, &AnyButHelpMenu[6], 108, false},
    {L"rename", L"rename.insert-search.anybut.posix-print", 30066, IDS_ACTION_SYNTAX_66, &AnyButHelpMenu[7], 108, false},
    {L"rename", L"rename.insert-search.anybut.posix-punct", 30067, IDS_ACTION_SYNTAX_67, &AnyButHelpMenu[8], 108, false},
    {L"rename", L"rename.insert-search.anybut.posix-space", 30068, IDS_ACTION_SYNTAX_68, &AnyButHelpMenu[9], 108, false},
    {L"rename", L"rename.insert-search.anybut.posix-upper", 30069, IDS_ACTION_SYNTAX_69, &AnyButHelpMenu[10], 108, false},
    {L"rename", L"rename.insert-search.anybut.posix-word", 30070, IDS_ACTION_SYNTAX_70, &AnyButHelpMenu[11], 108, false},
    {L"rename", L"rename.insert-search.anybut.posix-xdigit", 30071, IDS_ACTION_SYNTAX_71, &AnyButHelpMenu[12], 108, false},
    {L"rename", L"rename.insert-search.anybut.defineset", 30072, IDS_ACTION_SYNTAX_72, &AnyButHelpMenu[13], 108, false},
    {L"rename", L"rename.insert-search.zerowidthassert.bol", 30073, IDS_ACTION_SYNTAX_73, &ZeroWidthAssertions[0], 108, false},
    {L"rename", L"rename.insert-search.zerowidthassert.eol", 30074, IDS_ACTION_SYNTAX_74, &ZeroWidthAssertions[1], 108, false},
    {L"rename", L"rename.insert-search.zerowidthassert.wordb", 30075, IDS_ACTION_SYNTAX_75, &ZeroWidthAssertions[2], 108, false},
    {L"rename", L"rename.insert-search.zerowidthassert.nonwordb", 30076, IDS_ACTION_SYNTAX_76, &ZeroWidthAssertions[3], 108, false},
    {L"rename", L"rename.insert-search.zerowidthassert.plooka", 30077, IDS_ACTION_SYNTAX_77, &ZeroWidthAssertions[4], 108, false},
    {L"rename", L"rename.insert-search.zerowidthassert.nlooka", 30078, IDS_ACTION_SYNTAX_78, &ZeroWidthAssertions[5], 108, false},
    {L"rename", L"rename.insert-search.zerowidthassert.plookb", 30079, IDS_ACTION_SYNTAX_79, &ZeroWidthAssertions[6], 108, false},
    {L"rename", L"rename.insert-search.zerowidthassert.nlookb", 30080, IDS_ACTION_SYNTAX_80, &ZeroWidthAssertions[7], 108, false},
    {L"rename", L"rename.insert-search.or", 30081, IDS_ACTION_SYNTAX_81, &RegExpHelpMenu[4], 108, false},
    {L"rename", L"rename.insert-search.iteration.iteration-greedy", 30082, IDS_ACTION_SYNTAX_82, &IterationHelpMenu[0], 108, false},
    {L"rename", L"rename.insert-search.iteration.iteration-ungreedy", 30083, IDS_ACTION_SYNTAX_83, &IterationHelpMenu[1], 108, false},
    {L"rename", L"rename.insert-search.positiveiteration.iteration-greedy", 30084, IDS_ACTION_SYNTAX_84, &PositiveIterationHelpMenu[0], 108, false},
    {L"rename", L"rename.insert-search.positiveiteration.iteration-ungreedy", 30085, IDS_ACTION_SYNTAX_85, &PositiveIterationHelpMenu[1], 108, false},
    {L"rename", L"rename.insert-search.oneorzero", 30086, IDS_ACTION_SYNTAX_86, &RegExpHelpMenu[7], 108, false},
    {L"rename", L"rename.insert-search.zeroorone", 30087, IDS_ACTION_SYNTAX_87, &RegExpHelpMenu[8], 108, false},
    {L"rename", L"rename.insert-search.subexpression", 30088, IDS_ACTION_SYNTAX_88, &RegExpHelpMenu[9], 108, false},
    {L"rename", L"rename.insert-search.notcapturesubexp", 30089, IDS_ACTION_SYNTAX_89, &RegExpHelpMenu[10], 108, false},
    {L"rename", L"rename.insert-search.literals.leftparen", 30090, IDS_ACTION_SYNTAX_90, &LiteralsHelpMenu[0], 108, false},
    {L"rename", L"rename.insert-search.literals.rightparen", 30091, IDS_ACTION_SYNTAX_91, &LiteralsHelpMenu[1], 108, false},
    {L"rename", L"rename.insert-search.literals.leftbracket", 30092, IDS_ACTION_SYNTAX_92, &LiteralsHelpMenu[2], 108, false},
    {L"rename", L"rename.insert-search.literals.circumflex", 30093, IDS_ACTION_SYNTAX_93, &LiteralsHelpMenu[3], 108, false},
    {L"rename", L"rename.insert-search.literals.dollar", 30094, IDS_ACTION_SYNTAX_94, &LiteralsHelpMenu[4], 108, false},
    {L"rename", L"rename.insert-search.literals.dot", 30095, IDS_ACTION_SYNTAX_95, &LiteralsHelpMenu[5], 108, false},
    {L"rename", L"rename.insert-search.literals.pipe", 30096, IDS_ACTION_SYNTAX_96, &LiteralsHelpMenu[6], 108, false},
    {L"rename", L"rename.insert-search.literals.asterisk", 30097, IDS_ACTION_SYNTAX_97, &LiteralsHelpMenu[7], 108, false},
    {L"rename", L"rename.insert-search.literals.plus", 30098, IDS_ACTION_SYNTAX_98, &LiteralsHelpMenu[8], 108, false},
    {L"rename", L"rename.insert-search.literals.questionmark", 30099, IDS_ACTION_SYNTAX_99, &LiteralsHelpMenu[9], 108, false},
    {L"rename", L"rename.insert-search.literals.backslash", 30100, IDS_ACTION_SYNTAX_100, &LiteralsHelpMenu[10], 108, false},
    {L"rename", L"rename.insert-search.wordchar", 30101, IDS_ACTION_SYNTAX_101, &RegExpHelpMenu[13], 108, false},
    {L"rename", L"rename.insert-search.nonwordchar", 30102, IDS_ACTION_SYNTAX_102, &RegExpHelpMenu[14], 108, false},
    {L"rename", L"rename.insert-search.space", 30103, IDS_ACTION_SYNTAX_103, &RegExpHelpMenu[15], 108, false},
    {L"rename", L"rename.insert-search.nonspace", 30104, IDS_ACTION_SYNTAX_104, &RegExpHelpMenu[16], 108, false},
    {L"rename", L"rename.insert-search.digit", 30105, IDS_ACTION_SYNTAX_105, &RegExpHelpMenu[17], 108, false},
    {L"rename", L"rename.insert-search.nondigit", 30106, IDS_ACTION_SYNTAX_106, &RegExpHelpMenu[18], 108, false},
    {L"rename", L"rename.insert-search.number", 30107, IDS_ACTION_SYNTAX_107, &RegExpHelpMenu[20], 108, false},
    {L"rename", L"rename.insert-search.hexnumber", 30108, IDS_ACTION_SYNTAX_108, &RegExpHelpMenu[21], 108, false},
    {L"rename", L"rename.insert-search.word", 30109, IDS_ACTION_SYNTAX_109, &RegExpHelpMenu[22], 108, false},
    {L"rename", L"rename.insert-search.pathcomponent", 30110, IDS_ACTION_SYNTAX_110, &RegExpHelpMenu[23], 108, false},
    {L"rename", L"rename.insert-search.filename", 30111, IDS_ACTION_SYNTAX_111, &RegExpHelpMenu[24], 108, false},
    {L"rename", L"rename.insert-replace.dollar", 30112, IDS_ACTION_SYNTAX_112, &ReplaceHelpMenu[0], 109, false},
    {L"rename", L"rename.insert-replace.matchedsubexp", 30113, IDS_ACTION_SYNTAX_113, &ReplaceHelpMenu[1], 109, false},
    {L"rename", L"rename.name-menu", 107, IDS_ACTION_NAME_MENU, nullptr, 0, false},
    {L"rename", L"rename.search-menu", 110, IDS_ACTION_SEARCH_MENU, nullptr, 0, false},
    {L"rename", L"rename.replace-menu", 111, IDS_ACTION_REPLACE_MENU, nullptr, 0, false},
    {L"configuration", L"configuration.command.browse", 32000, IDS_ACTION_CONFIG_0, nullptr, 146, false, ExpCommandVariables, 1},
    {L"configuration", L"configuration.command.windir", 32001, IDS_ACTION_CONFIG_1, nullptr, 146, false, ExpCommandVariables, 2},
    {L"configuration", L"configuration.command.sysdir", 32002, IDS_ACTION_CONFIG_2, nullptr, 146, false, ExpCommandVariables, 3},
    {L"configuration", L"configuration.command.saldir", 32003, IDS_ACTION_CONFIG_3, nullptr, 146, false, ExpCommandVariables, 4},
    {L"configuration", L"configuration.command.envvar", 32004, IDS_ACTION_CONFIG_4, nullptr, 146, false, ExpCommandVariables, 30},
    {L"configuration", L"configuration.arguments.fullname", 32005, IDS_ACTION_CONFIG_5, nullptr, 192, false, ExpArgumentsVariables, 1},
    {L"configuration", L"configuration.arguments.drive", 32006, IDS_ACTION_CONFIG_6, nullptr, 192, false, ExpArgumentsVariables, 2},
    {L"configuration", L"configuration.arguments.path", 32007, IDS_ACTION_CONFIG_7, nullptr, 192, false, ExpArgumentsVariables, 3},
    {L"configuration", L"configuration.arguments.name", 32008, IDS_ACTION_CONFIG_8, nullptr, 192, false, ExpArgumentsVariables, 4},
    {L"configuration", L"configuration.arguments.namepart", 32009, IDS_ACTION_CONFIG_9, nullptr, 192, false, ExpArgumentsVariables, 5},
    {L"configuration", L"configuration.arguments.extpart", 32010, IDS_ACTION_CONFIG_10, nullptr, 192, false, ExpArgumentsVariables, 6},
    {L"configuration", L"configuration.arguments.fullpath", 32011, IDS_ACTION_CONFIG_11, nullptr, 192, false, ExpArgumentsVariables, 7},
    {L"configuration", L"configuration.arguments.windir", 32012, IDS_ACTION_CONFIG_12, nullptr, 192, false, ExpArgumentsVariables, 8},
    {L"configuration", L"configuration.arguments.sysdir", 32013, IDS_ACTION_CONFIG_13, nullptr, 192, false, ExpArgumentsVariables, 9},
    {L"configuration", L"configuration.arguments.dosfullname", 32014, IDS_ACTION_CONFIG_14, nullptr, 192, false, ExpArgumentsVariables, 10},
    {L"configuration", L"configuration.arguments.dosdrive", 32015, IDS_ACTION_CONFIG_15, nullptr, 192, false, ExpArgumentsVariables, 11},
    {L"configuration", L"configuration.arguments.dospath", 32016, IDS_ACTION_CONFIG_16, nullptr, 192, false, ExpArgumentsVariables, 12},
    {L"configuration", L"configuration.arguments.dosname", 32017, IDS_ACTION_CONFIG_17, nullptr, 192, false, ExpArgumentsVariables, 13},
    {L"configuration", L"configuration.arguments.dosnamepart", 32018, IDS_ACTION_CONFIG_18, nullptr, 192, false, ExpArgumentsVariables, 14},
    {L"configuration", L"configuration.arguments.dosextpart", 32019, IDS_ACTION_CONFIG_19, nullptr, 192, false, ExpArgumentsVariables, 15},
    {L"configuration", L"configuration.arguments.dosfullpath", 32020, IDS_ACTION_CONFIG_20, nullptr, 192, false, ExpArgumentsVariables, 16},
    {L"configuration", L"configuration.arguments.doswindir", 32021, IDS_ACTION_CONFIG_21, nullptr, 192, false, ExpArgumentsVariables, 17},
    {L"configuration", L"configuration.arguments.dossysdir", 32022, IDS_ACTION_CONFIG_22, nullptr, 192, false, ExpArgumentsVariables, 18},
    {L"configuration", L"configuration.arguments.envvar", 32023, IDS_ACTION_CONFIG_23, nullptr, 192, false, ExpArgumentsVariables, 30},
    {L"configuration", L"configuration.directory.drive", 32024, IDS_ACTION_CONFIG_24, nullptr, 194, false, ExpInitDirVariables, 1},
    {L"configuration", L"configuration.directory.path", 32025, IDS_ACTION_CONFIG_25, nullptr, 194, false, ExpInitDirVariables, 2},
    {L"configuration", L"configuration.directory.fullpath", 32026, IDS_ACTION_CONFIG_26, nullptr, 194, false, ExpInitDirVariables, 3},
    {L"configuration", L"configuration.directory.windir", 32027, IDS_ACTION_CONFIG_27, nullptr, 194, false, ExpInitDirVariables, 4},
    {L"configuration", L"configuration.directory.sysdir", 32028, IDS_ACTION_CONFIG_28, nullptr, 194, false, ExpInitDirVariables, 5},
    {L"configuration", L"configuration.directory.envvar", 32029, IDS_ACTION_CONFIG_29, nullptr, 194, false, ExpInitDirVariables, 30},
    {L"configuration", L"configuration.command-menu", 191, IDS_ACTION_COMMAND_MENU, nullptr, 0, false},
    {L"configuration", L"configuration.arguments-menu", 193, IDS_ACTION_ARGUMENTS_MENU, nullptr, 0, false},
    {L"configuration", L"configuration.directory-menu", 195, IDS_ACTION_DIRECTORY_MENU, nullptr, 0, false},
    {L"configuration", L"configuration.font-menu", 147, IDS_MENU_FONT, nullptr, 0, false},
    {L"configuration", L"configuration.font-custom", 610, IDS_MENU_CUSTOMFONT, nullptr, 0, false},
    {L"configuration", L"configuration.font-default", 613, IDS_MENU_AUTOFONT, nullptr, 0, false},
};
}
plugin_actions::ViewerThreadLifetime Threads;
plugin_actions::ActionCallGate& Calls() { static plugin_actions::ActionCallGate gate; return gate; }
const Definition* Definitions(std::size_t& count) { count = sizeof(Entries) / sizeof(Entries[0]); return Entries; }
const Definition* Command(const wchar_t* context, unsigned command)
{
    if (!context) return nullptr;
    for (const auto& entry : Entries) if (entry.Command == command && !wcscmp(entry.Context, context)) return &entry;
    return nullptr;
}
const Definition* Syntax(unsigned edit, const CVarStrHelpMenuItem* syntax)
{
    for (const auto& entry : Entries) if (entry.Edit == edit && entry.Syntax == syntax) return &entry;
    return nullptr;
}
std::optional<plugin_actions::DialogActionIdentity> Lookup(const wchar_t* context, unsigned command)
{
    if (!context || (wcscmp(context, L"rename") && wcscmp(context, L"configuration"))) return {};
    if (command == PaletteCommand) return plugin_actions::DialogActionIdentity{!wcscmp(context, L"rename") ? L"rename.palette" : L"configuration.palette", SALLY_ACTION_ADAPTER_PALETTE, PaletteCommand};
    if (const auto entry = Command(context, command)) return plugin_actions::DialogActionIdentity{entry->Id, command, command};
    return {};
}
std::optional<plugin_actions::DialogActionIdentity> Adapter(const wchar_t* context, std::uint64_t adapter)
{
    if (adapter == SALLY_ACTION_ADAPTER_PALETTE) return Lookup(context, PaletteCommand);
    return adapter <= UINT_MAX ? Lookup(context, static_cast<unsigned>(adapter)) : std::nullopt;
}
void RefreshLabels(plugin_actions::DialogActionWindow& owner, const wchar_t* context, CGUIMenuPopupAbstract* menu)
{
    if (!owner.Connected() || !menu) return;
    for (int index = 0; index < menu->GetItemCount(); ++index)
    {
        MENU_ITEM_INFO item{}; item.Mask = MENU_MASK_ID | MENU_MASK_SUBMENU;
        if (!menu->GetItemInfo(index, TRUE, &item)) continue;
        if (item.SubMenu)
        {
            RefreshLabels(owner, context, item.SubMenu);
            // Legacy popup IDs overlap leaf commands; only leaves name actions.
            continue;
        }
        const auto entry = Command(context, item.ID);
        if (!entry && item.ID != PaletteCommand) continue;
        auto label = owner.MenuLabel(item.ID, LangStr(entry ? entry->Label : IDS_ACTION_PALETTE).c_str());
        item.Mask = MENU_MASK_STRING; item.String = label.data(); menu->SetItemInfo(index, TRUE, &item);
    }
}
bool ExpandSyntax(HWND parent, const Definition& entry, char* buffer)
{
    const auto item = entry.Syntax;
    if (!item) return false;
    const char* start = entry.Variable ? "$(" : "";
    const char* end = entry.Variable ? ")" : "";
    char param[1024]{};
    if (item->FParameterGetValue)
    {
        if (!item->FParameterGetValue(parent, param)) return false;
        if (item->VariableName && *param) SalPrintf(buffer, 1024, "%s%s:%s%s", start, item->VariableName, param, end);
        else SalPrintf(buffer, 1024, "%s%s%s", start, item->VariableName ? item->VariableName : param, end);
    }
    else SalPrintf(buffer, 1024, "%s%s%s", start, item->VariableName, end);
    return true;
}
}
extern "C" SallyActionStatusV1 SALLY_ACTION_CALL SallyPluginConnectActionsV1(const SallyActionHostV1* host, std::uint64_t connection, SallyActionPluginV1* plugin)
{
    return sally::plugin_actions::Connect(host, connection, plugin);
}
