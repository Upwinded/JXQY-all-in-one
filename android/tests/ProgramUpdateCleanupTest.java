package com.upwinded.jxqy;

import java.io.IOException;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;
import java.nio.file.Path;
import java.util.Arrays;
import java.util.Comparator;
import java.util.stream.Stream;

public final class ProgramUpdateCleanupTest
{
	private static void check(boolean condition, String message)
	{
		if (!condition)
		{
			throw new AssertionError(message);
		}
	}

	public static void main(String[] args) throws Exception
	{
		Path temporaryDirectory = Files.createDirectories(Path.of("tmp")).toRealPath();
		Path root = Files.createTempDirectory(temporaryDirectory, "program-update-cleanup-");
		try
		{
			Path downloads = Files.createDirectories(root.resolve("files/Download"));
			Path updates = downloads.resolve("updates");
			ProgramUpdateCleanup.deleteUpdatePackages(null);
			ProgramUpdateCleanup.deleteUpdatePackages(downloads.toFile());
			check(!Files.exists(updates), "startup without an update does not create directories");

			Files.createDirectories(updates.resolve("download"));
			Files.write(updates.resolve("jxqy-update.apk"), new byte[] { 1, 2, 3 });
			Files.write(updates.resolve("jxqy-old-version.apk"), new byte[] { 4, 5, 6 });
			Files.write(updates.resolve("download/program-update.download"), new byte[] { 7 });
			Path resource = root.resolve("files/assets/game/resource.bin");
			Path save = root.resolve("files/save/game.ini");
			Path resourcePartial = root.resolve("files/assets/.jxqy-update/downloads/resource.part");
			Path otherDownload = downloads.resolve("other.download");
			byte[] protectedBytes = "resource and save data".getBytes(StandardCharsets.UTF_8);
			for (Path path : new Path[] { resource, save, resourcePartial, otherDownload })
			{
				Files.createDirectories(path.getParent());
				Files.write(path, protectedBytes);
			}
			ProgramUpdateCleanup.deleteUpdatePackages(downloads.toFile());
			check(!Files.exists(updates), "all program packages and unfinished downloads are removed at startup");
			for (Path path : new Path[] { resource, save, resourcePartial, otherDownload })
			{
				check(Arrays.equals(Files.readAllBytes(path), protectedBytes),
					"resources, saves, resource progress and other downloads remain unchanged");
			}
			ProgramUpdateCleanup.deleteUpdatePackages(downloads.toFile());
			check(Files.isDirectory(downloads), "repeated cleanup preserves the downloads root");
			Path cache = root.resolve("cache");
			Files.createDirectories(cache.resolve("resource-import"));
			Files.write(cache.resolve("resource-import/import.zip"), new byte[] { 1 });
			Files.write(cache.resolve("keep.bin"), protectedBytes);
			ProgramUpdateCleanup.deleteCacheDirectory(cache.toFile(), "resource-import");
			check(!Files.exists(cache.resolve("resource-import")) &&
				Arrays.equals(Files.readAllBytes(cache.resolve("keep.bin")), protectedBytes),
				"manual cleanup removes imported package copies while preserving other application cache files");

			Files.write(updates, protectedBytes);
			boolean failed = false;
			try
			{
				ProgramUpdateCleanup.deleteUpdatePackages(downloads.toFile());
			}
			catch (IOException expected)
			{
				failed = true;
			}
			check(failed && Arrays.equals(Files.readAllBytes(updates), protectedBytes),
				"an unexpected file at the update directory is preserved and reported");
			System.out.println("ProgramUpdateCleanup tests passed");
		}
		finally
		{
			check(root.toRealPath().getParent().equals(temporaryDirectory), "fixture cleanup stays inside workspace tmp");
			try (Stream<Path> paths = Files.walk(root))
			{
				for (Path path : paths.sorted(Comparator.reverseOrder()).toArray(Path[]::new))
				{
					Files.delete(path);
				}
			}
		}
	}
}
