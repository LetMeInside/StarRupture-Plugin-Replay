# ModLoader README compatibility

The limits below come from the AlienX ModLoader README renderer and fetcher. The browser was introduced in v1.28.0. [ModLoader v1.28.0 release](https://github.com/StarRupture-ModLoader/StarRupture-ModLoader/releases/tag/v1.28.0)

| Constraint | Browser behavior |
| --- | --- |
| Image count | Up to eight distinct accepted image URLs per README. Excess images fall back to alt text. |
| Encoded image data | Up to 2 MiB per image and 6 MiB combined. |
| Dimensions | Up to 2,048 pixels per side and 4,000,000 pixels total, checked before decode. The post-decode texture job also rejects dimensions over 4,096 pixels per side. |
| Formats | PNG, JPEG, GIF, WebP, and BMP signatures are admitted, subject to valid headers and successful decode through the loader texture API and Windows Imaging Component. SVG/SVGZ, XML, and HTML images are refused. |
| Absolute image URLs | Allowed HTTPS URLs on `raw.githubusercontent.com` and `user-images.githubusercontent.com`, or valid `github.com/<owner>/<repo>/raw/...` and `github.com/user-attachments/...` paths. Addresses are capped at 200 bytes. User info, ports, backslashes, control characters, and non-ASCII characters are disallowed. |
| Relative image paths | Resolved against the directory of the index's raw GitHub README URL at its repository/ref. A leading slash refers to that root, `.` and `..` normalize within it, query strings are retained and fragments dropped. Protocol-relative addresses are refused. The resolved address must pass the same URL rules. |

The README fetch is capped at 512 KiB and the parser consumes up to 128 KiB and 1,500 blocks. It supports headings (three display levels), paragraphs, two list nesting levels, code, bold, pipe tables, images and links. HTML `img` and `br` have special handling. Most HTML tags are stripped, block quote markers are dropped, and the default font maps or drops some symbols. Ordinary repository-relative document links work on GitHub. The in-game renderer only makes allowlisted absolute HTTPS links clickable, including GitHub, Nexus and YouTube. Keep essential player instructions in the README body.

Replay uses one image at the repository-relative path `Docs/Images/Banner.jpg`. It is encoded directly from the original 2,172 × 724 PNG with a proportional resize to 2,046 × 682 pixels and JPEG quality 95. The encoded file is 806,373 bytes. The browser resolves its path using the same convention as MiniMap and MainMap's README banners. The released browser entry needs to point at a raw README containing the asset at the matching repository ref.
