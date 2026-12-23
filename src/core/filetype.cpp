// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2015-2026 Ronny Krueger

#include "filetype.h"

bool FileType::analyzeExtension(const QString &filename, Generic &generic, Specific &specific)
{
	generic  = GT_UNKNOWN;
	specific = ST_UNKNOWN;

	int p = filename.lastIndexOf(".");

	if(p == -1) return false;

	QString ext = filename.mid(p + 1);

	// IMAGES
	if(ext.compare("jpg", Qt::CaseInsensitive) == 0) {
		specific = ST_JPEG;
	} else if(ext.compare("jpeg", Qt::CaseInsensitive) == 0) {
		specific = ST_JPEG;
	} else if(ext.compare("png", Qt::CaseInsensitive) == 0) {
		specific = ST_PNG;
	} else if(ext.compare("gif", Qt::CaseInsensitive) == 0) {
		specific = ST_GIF;
	} else if(ext.compare("bmp", Qt::CaseInsensitive) == 0) {
		specific = ST_BMP;
	} else if(ext.compare("pbm", Qt::CaseInsensitive) == 0) {
		specific = ST_PBM;
	} else if(ext.compare("pgm", Qt::CaseInsensitive) == 0) {
		specific = ST_PGM;
	} else if(ext.compare("ppm", Qt::CaseInsensitive) == 0) {
		specific = ST_PPM;
	} else if(ext.compare("xbm", Qt::CaseInsensitive) == 0) {
		specific = ST_XBM;
	} else if(ext.compare("xpm", Qt::CaseInsensitive) == 0) {
		specific = ST_XPM;
	} else if(ext.compare("tif", Qt::CaseInsensitive) == 0) {
		specific = ST_TIF;
	} else if(ext.compare("tiff", Qt::CaseInsensitive) == 0) {
		specific = ST_TIF;
	} else if(ext.compare("tga", Qt::CaseInsensitive) == 0) {
		specific = ST_TGA;


	// RAW IMAGES
	} else if(ext.compare("rw2", Qt::CaseInsensitive) == 0) {
		specific = ST_RW2;
	} else if(ext.compare("raw", Qt::CaseInsensitive) == 0) {
		specific = ST_RAW;
	} else if(ext.compare("crw", Qt::CaseInsensitive) == 0) {
		specific = ST_CRW;
	} else if(ext.compare("dng", Qt::CaseInsensitive) == 0) {
		specific = ST_DNG;

	// VIDEOS
	} else if(ext.compare("mkv", Qt::CaseInsensitive) == 0) {
		specific = ST_MKV;
	} else if(ext.compare("avi", Qt::CaseInsensitive) == 0) {
		specific = ST_AVI;
	} else if(ext.compare("mp4", Qt::CaseInsensitive) == 0) {
		specific = ST_MP4;
	} else if(ext.compare("mov", Qt::CaseInsensitive) == 0) {
		specific = ST_MOV;

	// AUDIO
	} else if(ext.compare("mp3", Qt::CaseInsensitive) == 0) {
		specific = ST_MP3;
	} else if(ext.compare("flac", Qt::CaseInsensitive) == 0) {
		specific = ST_FLAC;
	} else if(ext.compare("wav", Qt::CaseInsensitive) == 0) {
		specific = ST_WAV;
	}

	if((specific >= ST_IMAGEMIN) && (specific <= ST_IMAGEMAX)) {
		generic = GT_IMAGE;
	} else if((specific >= ST_RAWIMAGEMIN) && (specific <= ST_RAWIMAGEMAX)) {
		generic = GT_RAWIMAGE;
	} else if((specific >= ST_VIDEOMIN) && (specific <= ST_VIDEOMAX)) {
		generic = GT_VIDEO;
	} else if((specific >= ST_AUDIOMIN) && (specific <= ST_AUDIOMAX)) {
		generic = GT_AUDIO;
	}

	return true;
}
