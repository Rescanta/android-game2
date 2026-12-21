package com.epicgames.unreal;

import android.app.Activity;
import android.content.Intent;
import android.database.Cursor;
import android.media.AudioFormat;
import android.media.MediaCodec;
import android.media.MediaExtractor;
import android.media.MediaFormat;
import android.net.Uri;
import android.provider.OpenableColumns;
import android.util.Log;

import java.io.File;
import java.io.RandomAccessFile;
import java.nio.ByteBuffer;
import java.nio.ByteOrder;

/**
 * Android document picker + native MediaExtractor/MediaCodec decoder for Settings -> ADD MUSIC.
 * Uses ACTION_OPEN_DOCUMENT ("audio/*"), requiring zero storage permissions on Android 8..16,
 * and decodes MP3/OGG/WAV/M4A/AAC/FLAC/OPUS into a 16-bit PCM WAV inside app-private storage.
 */
public final class CustomMusicHelper
{
	private static final String TAG = "CustomMusicHelper";
	private static final long MAX_DECODE_BYTES = 180L * 1024L * 1024L; // ~17 min stereo 44.1 kHz safety cap

	private CustomMusicHelper() {}

	public static void launchPicker(final GameActivity activity, final int requestCode)
	{
		activity.runOnUiThread(new Runnable()
		{
			@Override
			public void run()
			{
				try
				{
					Intent intent = new Intent(Intent.ACTION_OPEN_DOCUMENT);
					intent.addCategory(Intent.CATEGORY_OPENABLE);
					intent.setType("audio/*");
					activity.startActivityForResult(intent, requestCode);
				}
				catch (Throwable t)
				{
					Log.e(TAG, "Failed to open audio picker", t);
					activity.nativeOnCustomMusicPicked(false, false, "", "", "Could not open file picker");
				}
			}
		});
	}

	public static void handleActivityResult(final GameActivity activity, final int resultCode, final Intent data)
	{
		if (resultCode != Activity.RESULT_OK || data == null || data.getData() == null)
		{
			activity.nativeOnCustomMusicPicked(false, true, "", "", "");
			return;
		}
		final Uri uri = data.getData();
		new Thread(new Runnable()
		{
			@Override
			public void run()
			{
				decodeAndNotify(activity, uri);
			}
		}, "CustomMusicDecode").start();
	}

	private static String queryDisplayName(Activity activity, Uri uri)
	{
		Cursor cursor = null;
		try
		{
			cursor = activity.getContentResolver().query(uri, new String[] { OpenableColumns.DISPLAY_NAME }, null, null, null);
			if (cursor != null && cursor.moveToFirst())
			{
				int idx = cursor.getColumnIndex(OpenableColumns.DISPLAY_NAME);
				if (idx >= 0)
				{
					String name = cursor.getString(idx);
					if (name != null && !name.trim().isEmpty())
					{
						return name.trim();
					}
				}
			}
		}
		catch (Throwable ignored)
		{
		}
		finally
		{
			if (cursor != null)
			{
				cursor.close();
			}
		}
		String last = uri.getLastPathSegment();
		return (last != null && !last.trim().isEmpty()) ? last.trim() : "Custom Music";
	}

	private static void writeWavHeader(RandomAccessFile raf, int sampleRate, int channels, long dataBytes) throws Exception
	{
		raf.seek(0);
		int bitsPerSample = 16;
		int byteRate = sampleRate * channels * (bitsPerSample / 8);
		int blockAlign = channels * (bitsPerSample / 8);
		long riffSize = 36L + dataBytes;

		byte[] h = new byte[44];
		h[0] = 'R'; h[1] = 'I'; h[2] = 'F'; h[3] = 'F';
		putIntLE(h, 4, (int) Math.min(riffSize, 0x7FFFFFFFL));
		h[8] = 'W'; h[9] = 'A'; h[10] = 'V'; h[11] = 'E';
		h[12] = 'f'; h[13] = 'm'; h[14] = 't'; h[15] = ' ';
		putIntLE(h, 16, 16);
		putShortLE(h, 20, 1); // PCM
		putShortLE(h, 22, channels);
		putIntLE(h, 24, sampleRate);
		putIntLE(h, 28, byteRate);
		putShortLE(h, 32, blockAlign);
		putShortLE(h, 34, bitsPerSample);
		h[36] = 'd'; h[37] = 'a'; h[38] = 't'; h[39] = 'a';
		putIntLE(h, 40, (int) Math.min(dataBytes, 0x7FFFFFFFL));
		raf.write(h);
	}

	private static void putShortLE(byte[] b, int off, int v)
	{
		b[off] = (byte) (v & 0xFF);
		b[off + 1] = (byte) ((v >> 8) & 0xFF);
	}

	private static void putIntLE(byte[] b, int off, int v)
	{
		b[off] = (byte) (v & 0xFF);
		b[off + 1] = (byte) ((v >> 8) & 0xFF);
		b[off + 2] = (byte) ((v >> 16) & 0xFF);
		b[off + 3] = (byte) ((v >> 24) & 0xFF);
	}

	/** Convert float PCM (if codec outputs ENCODING_PCM_FLOAT) to 16-bit LE PCM, and downmix >2 channels to stereo. */
	private static byte[] normalizePcm(byte[] src, int len, int channels, int pcmEncoding)
	{
		if (pcmEncoding == AudioFormat.ENCODING_PCM_FLOAT)
		{
			int inSamples = len / 4;
			ByteBuffer fb = ByteBuffer.wrap(src, 0, inSamples * 4).order(ByteOrder.LITTLE_ENDIAN);
			int outCh = Math.min(2, Math.max(1, channels));
			int frames = inSamples / Math.max(1, channels);
			byte[] dst = new byte[frames * outCh * 2];
			int outPos = 0;
			for (int f = 0; f < frames; f++)
			{
				for (int c = 0; c < channels; c++)
				{
					float v = fb.getFloat();
					if (c < outCh)
					{
						int s = Math.max(-32768, Math.min(32767, Math.round(v * 32767.0f)));
						dst[outPos++] = (byte) (s & 0xFF);
						dst[outPos++] = (byte) ((s >> 8) & 0xFF);
					}
				}
			}
			return dst;
		}
		if (channels <= 2)
		{
			if (len == src.length)
			{
				return src;
			}
			byte[] exact = new byte[len];
			System.arraycopy(src, 0, exact, 0, len);
			return exact;
		}
		int frameBytes = channels * 2;
		int frames = len / frameBytes;
		byte[] dst = new byte[frames * 4];
		for (int i = 0; i < frames; i++)
		{
			int base = i * frameBytes;
			dst[i * 4] = src[base];
			dst[i * 4 + 1] = src[base + 1];
			dst[i * 4 + 2] = src[base + 2];
			dst[i * 4 + 3] = src[base + 3];
		}
		return dst;
	}

	private static void decodeAndNotify(GameActivity activity, Uri uri)
	{
		MediaExtractor extractor = null;
		MediaCodec codec = null;
		RandomAccessFile raf = null;
		File tmpFile = null;
		try
		{
			String displayName = queryDisplayName(activity, uri);
			File dir = new File(activity.getFilesDir(), "CustomMusic");
			if (!dir.exists())
			{
				dir.mkdirs();
			}
			long stamp = System.currentTimeMillis();
			tmpFile = new File(dir, "custom_" + stamp + ".tmp");
			File outFile = new File(dir, "custom_" + stamp + ".wav");

			extractor = new MediaExtractor();
			extractor.setDataSource(activity, uri, null);

			int audioTrack = -1;
			MediaFormat format = null;
			String mime = null;
			for (int i = 0; i < extractor.getTrackCount(); i++)
			{
				MediaFormat f = extractor.getTrackFormat(i);
				String m = f.getString(MediaFormat.KEY_MIME);
				if (m != null && m.startsWith("audio/"))
				{
					audioTrack = i;
					format = f;
					mime = m;
					break;
				}
			}
			if (audioTrack < 0 || format == null || mime == null)
			{
				activity.nativeOnCustomMusicPicked(false, false, "", "", "No audio track in file");
				return;
			}
			extractor.selectTrack(audioTrack);

			int sampleRate = format.containsKey(MediaFormat.KEY_SAMPLE_RATE) ? format.getInteger(MediaFormat.KEY_SAMPLE_RATE) : 44100;
			int channels = format.containsKey(MediaFormat.KEY_CHANNEL_COUNT) ? format.getInteger(MediaFormat.KEY_CHANNEL_COUNT) : 2;
			int pcmEncoding = format.containsKey(MediaFormat.KEY_PCM_ENCODING) ? format.getInteger(MediaFormat.KEY_PCM_ENCODING) : AudioFormat.ENCODING_PCM_16BIT;
			int outChannels = Math.min(2, Math.max(1, channels));

			raf = new RandomAccessFile(tmpFile, "rw");
			writeWavHeader(raf, sampleRate, outChannels, 0);
			long totalDataBytes = 0;

			if ("audio/raw".equals(mime))
			{
				ByteBuffer buf = ByteBuffer.allocate(65536);
				while (totalDataBytes < MAX_DECODE_BYTES)
				{
					buf.clear();
					int read = extractor.readSampleData(buf, 0);
					if (read < 0)
					{
						break;
					}
					byte[] chunk = new byte[read];
					buf.get(chunk, 0, read);
					byte[] outChunk = normalizePcm(chunk, read, channels, pcmEncoding);
					raf.write(outChunk, 0, outChunk.length);
					totalDataBytes += outChunk.length;
					extractor.advance();
				}
			}
			else
			{
				codec = MediaCodec.createDecoderByType(mime);
				codec.configure(format, null, null, 0);
				codec.start();

				MediaCodec.BufferInfo info = new MediaCodec.BufferInfo();
				boolean inputDone = false;
				boolean outputDone = false;
				byte[] scratch = new byte[65536];

				while (!outputDone && totalDataBytes < MAX_DECODE_BYTES)
				{
					if (!inputDone)
					{
						int inIdx = codec.dequeueInputBuffer(10000);
						if (inIdx >= 0)
						{
							ByteBuffer inBuf = codec.getInputBuffer(inIdx);
							if (inBuf != null)
							{
								inBuf.clear();
								int sampleSize = extractor.readSampleData(inBuf, 0);
								if (sampleSize < 0)
								{
									codec.queueInputBuffer(inIdx, 0, 0, 0, MediaCodec.BUFFER_FLAG_END_OF_STREAM);
									inputDone = true;
								}
								else
								{
									long pts = extractor.getSampleTime();
									codec.queueInputBuffer(inIdx, 0, sampleSize, Math.max(0L, pts), 0);
									extractor.advance();
								}
							}
						}
					}

					int outIdx = codec.dequeueOutputBuffer(info, 10000);
					if (outIdx >= 0)
					{
						if (info.size > 0)
						{
							ByteBuffer outBuf = codec.getOutputBuffer(outIdx);
							if (outBuf != null)
							{
								outBuf.position(info.offset);
								outBuf.limit(info.offset + info.size);
								if (scratch.length < info.size)
								{
									scratch = new byte[info.size];
								}
								outBuf.get(scratch, 0, info.size);
								byte[] toWrite = normalizePcm(scratch, info.size, channels, pcmEncoding);
								raf.write(toWrite, 0, toWrite.length);
								totalDataBytes += toWrite.length;
							}
						}
						codec.releaseOutputBuffer(outIdx, false);
						if ((info.flags & MediaCodec.BUFFER_FLAG_END_OF_STREAM) != 0)
						{
							outputDone = true;
						}
					}
					else if (outIdx == MediaCodec.INFO_OUTPUT_FORMAT_CHANGED)
					{
						MediaFormat outFmt = codec.getOutputFormat();
						if (outFmt.containsKey(MediaFormat.KEY_SAMPLE_RATE))
						{
							sampleRate = outFmt.getInteger(MediaFormat.KEY_SAMPLE_RATE);
						}
						if (outFmt.containsKey(MediaFormat.KEY_CHANNEL_COUNT))
						{
							channels = outFmt.getInteger(MediaFormat.KEY_CHANNEL_COUNT);
							outChannels = Math.min(2, Math.max(1, channels));
						}
						if (outFmt.containsKey(MediaFormat.KEY_PCM_ENCODING))
						{
							pcmEncoding = outFmt.getInteger(MediaFormat.KEY_PCM_ENCODING);
						}
					}
				}
			}

			int frameBytes = outChannels * 2;
			totalDataBytes -= (totalDataBytes % frameBytes);
			if (totalDataBytes < frameBytes * 100L)
			{
				raf.close();
				raf = null;
				tmpFile.delete();
				activity.nativeOnCustomMusicPicked(false, false, "", "", "Audio file was empty");
				return;
			}

			writeWavHeader(raf, sampleRate, outChannels, totalDataBytes);
			raf.close();
			raf = null;

			if (!tmpFile.renameTo(outFile))
			{
				tmpFile.delete();
				activity.nativeOnCustomMusicPicked(false, false, "", "", "Could not save audio file");
				return;
			}
			tmpFile = null;

			Log.i(TAG, "Decoded custom music: " + displayName + " -> " + outFile.getAbsolutePath()
				+ " (" + sampleRate + " Hz, " + outChannels + " ch, " + totalDataBytes + " bytes)");
			activity.nativeOnCustomMusicPicked(true, false, outFile.getAbsolutePath(), displayName, "");
		}
		catch (Throwable t)
		{
			Log.e(TAG, "Failed to decode custom music", t);
			activity.nativeOnCustomMusicPicked(false, false, "", "", "Could not decode audio file");
		}
		finally
		{
			try { if (codec != null) { codec.stop(); codec.release(); } } catch (Throwable ignored) {}
			try { if (extractor != null) { extractor.release(); } } catch (Throwable ignored) {}
			try { if (raf != null) { raf.close(); } } catch (Throwable ignored) {}
			if (tmpFile != null && tmpFile.exists()) { tmpFile.delete(); }
		}
	}
}
