--[[
  Pandoc lua filter used to generate the README.md of a module from its
  docbook documentation, preprocessed with readme.md.xsl:

    xsltproc --xinclude readme.md.xsl module.xml \
      | pandoc -f docbook -t gfm --wrap=none --lua-filter readme.md.lua

  It makes the output look like a README on GitHub and in a text viewer:
  - the document title becomes the only level 1 heading, the chapters are
    level 2, and so on
  - a table of contents is inserted after the authors and copyright block
  - the docbook ids are replaced by the GitHub heading anchors, and the
    internal links are rewritten to point to them
  - code blocks are always fenced
  - notes and warnings become GitHub alerts
  - relative image paths are made relative to the module directory

  The same filter is used to generate the HTML documentation of a module
  with pandoc (-t html5 --standalone). In that case the headings keep the
  GitHub anchors as ids, code blocks, tables and figures are left to the
  HTML writer, notes and warnings become div elements with the docbook
  element name as class, and the image paths are not changed.
]]

local stringify = pandoc.utils.stringify

local html = FORMAT:match('html') ~= nil

-- the README.md is in the module directory, the images are in doc/, next
-- to the generated HTML file
local image_prefix = html and '' or 'doc/'

-- number of heading levels shown in the table of contents, counted from
-- the chapter level
local toc_depth = 3

local function shift_headers(blocks)
	return blocks:walk({
		Header = function(h)
			h.level = math.min(h.level + 1, 6)
			return h
		end,
	})
end

-- GitHub anchor for a heading text: lower case, only letters, digits,
-- spaces, '-' and '_' are kept, spaces become '-'
local function github_slug(text)
	local out = {}
	for _, c in utf8.codes(text) do
		local ch = utf8.char(c)
		if c >= 128 then
			out[#out + 1] = ch
		elseif ch:match('[%w_%-]') then
			out[#out + 1] = ch:lower()
		elseif ch == ' ' then
			out[#out + 1] = '-'
		end
	end
	return table.concat(out)
end

-- Collect the ids of the docbook elements that are not headings, so that
-- links to them can point to the heading of the section they belong to.
-- The docbook reader puts all headings at the top level of the document.
local function collect_ids(blocks, ids)
	local anchor
	local function add(el)
		local id = el.identifier
		if id and id ~= '' and anchor and not ids[id] then
			ids[id] = anchor
		end
	end
	local collector = {}
	for _, t in ipairs({ 'Div', 'Span', 'Link', 'Code', 'Image', 'CodeBlock',
			'Table', 'Figure' }) do
		collector[t] = add
	end
	for _, b in ipairs(blocks) do
		if b.t == 'Header' then
			anchor = b.attributes['md-anchor']
		else
			add(b)
			pandoc.Blocks({ b }):walk(collector)
		end
	end
end

-- Remove all ids and attributes that the gfm writer would turn into raw
-- HTML, keeping the content.
local strip_ids = {
	Span = function(s)
		if s.identifier ~= '' or #s.classes > 0 then
			return s.content
		end
	end,
	Code = function(c)
		c.attr = pandoc.Attr()
		return c
	end,
	Link = function(l)
		l.attr = pandoc.Attr()
		return l
	end,
	Image = function(i)
		i.attr = pandoc.Attr()
		local src = i.src
		if not src:match('^%a[%w+.-]*:') and not src:match('^/') then
			i.src = image_prefix .. src:gsub('^%./', '')
		end
		return i
	end,
}

local alert_types = {
	note = 'NOTE',
	tip = 'TIP',
	important = 'IMPORTANT',
	warning = 'WARNING',
	caution = 'CAUTION',
}

local function fence_for(text)
	local longest = 2
	for run in text:gmatch('`+') do
		if #run > longest then
			longest = #run
		end
	end
	return string.rep('`', longest + 1)
end

local function tighten(l)
	for _, item in ipairs(l.content) do
		if #item ~= 1 or item[1].t ~= 'Para' then
			return nil
		end
	end
	for _, item in ipairs(l.content) do
		item[1] = pandoc.Plain(item[1].content)
	end
	return l
end

local alert_titles = {
	note = 'Note',
	tip = 'Tip',
	important = 'Important',
	warning = 'Warning',
	caution = 'Caution',
}

local blocks_filter = {
	CodeBlock = function(cb)
		if html then
			return nil
		end
		local fence = fence_for(cb.text)
		local text = cb.text:gsub('%s+$', '')
		local lang = cb.classes[1] or ''
		return pandoc.RawBlock('markdown', fence .. lang .. '\n' .. text .. '\n' .. fence)
	end,

	Div = function(div)
		local class = div.classes[1]
		local content = div.content
		-- docbook titles of notes, formal paragraphs, ... become bold text
		if class == 'title' or class == 'formalpara-title' then
			return pandoc.Para({ pandoc.Strong(stringify(content)) })
		end
		if alert_types[class] and html then
			content:insert(1, pandoc.Para({ pandoc.Strong(alert_titles[class]) }))
			return pandoc.Div(content, pandoc.Attr('', { class }))
		end
		if alert_types[class] then
			-- the alert marker must be on the line before the text
			local marker = pandoc.RawInline('markdown', '[!' .. alert_types[class] .. ']\n')
			local first = content[1]
			if first and (first.t == 'Para' or first.t == 'Plain') then
				first.content:insert(1, marker)
			else
				content:insert(1, pandoc.Plain({ marker }))
			end
			return pandoc.BlockQuote(content)
		end
		return content
	end,

	-- lists with one paragraph per item are rendered as compact lists
	BulletList = function(l)
		return tighten(l)
	end,
	OrderedList = function(l)
		return tighten(l)
	end,

	-- gfm tables have no caption, put it after the table
	Table = function(tbl)
		local caption = stringify(tbl.caption.long)
		if html or caption == '' then
			return nil
		end
		tbl.caption = { long = pandoc.Blocks({}) }
		return { tbl, pandoc.Para({ pandoc.Emph(caption) }) }
	end,

	Figure = function(fig)
		if html then
			return nil
		end
		local blocks = pandoc.List()
		fig.content:walk({
			Image = function(img)
				img.caption = pandoc.Inlines(stringify(fig.caption.long))
				blocks:insert(pandoc.Para({ img }))
			end,
		})
		local caption = stringify(fig.caption.long)
		if caption ~= '' then
			blocks:insert(pandoc.Para({ pandoc.Emph(caption) }))
		end
		return blocks
	end,
}

function Pandoc(doc)
	local blocks = shift_headers(doc.blocks)

	-- give each heading its GitHub anchor, keep the docbook id for links
	local used = {}
	local anchors = {}
	-- the title and the toc headings come before the others
	for _, text in ipairs({ stringify(doc.meta.title or ''), 'Table of Contents' }) do
		local slug = github_slug(text)
		used[slug] = (used[slug] or 0) + 1
	end
	blocks = blocks:walk({
		Header = function(h)
			local slug = github_slug(stringify(h.content))
			local anchor = slug
			if used[slug] then
				anchor = slug .. '-' .. used[slug]
				used[slug] = used[slug] + 1
			else
				used[slug] = 1
			end
			if h.identifier ~= '' then
				anchors[h.identifier] = anchor
			end
			h.attributes['md-anchor'] = anchor
			return h
		end,
	})
	collect_ids(blocks, anchors)

	-- table of contents
	local toc_blocks = blocks:walk({
		Header = function(h)
			return pandoc.Header(h.level, h.content,
				pandoc.Attr(h.attributes['md-anchor']))
		end,
	})
	local toc = pandoc.structure.table_of_contents(toc_blocks,
		{ toc_depth = toc_depth + 1 })

	-- rewrite internal links, drop all ids
	blocks = blocks:walk({
		Link = function(l)
			if l.target == '' or l.target == '#' then
				return l.content
			end
			local target = l.target:match('^#(.+)$')
			if target then
				local anchor = anchors[target]
				if anchor then
					l.target = '#' .. anchor
				else
					return l.content
				end
			end
			return l
		end,
	})
	blocks = blocks:walk(strip_ids)
	blocks = blocks:walk({
		Header = function(h)
			h.attr = pandoc.Attr(html and h.attributes['md-anchor'] or '')
			return h
		end,
	})
	blocks = blocks:walk(blocks_filter)

	-- the html writer needs ids on the headings that GitHub generates itself
	local function heading_id(text)
		return html and github_slug(text) or ''
	end

	-- title, authors and copyright, toc, content
	local out = pandoc.List()
	local title = stringify(doc.meta.title or '')
	if title ~= '' then
		out:insert(pandoc.Header(1, pandoc.Inlines(doc.meta.title),
			pandoc.Attr(heading_id(title))))
	end
	local first_header
	for i, b in ipairs(blocks) do
		if b.t == 'Header' then
			first_header = i
			break
		end
	end
	first_header = first_header or (#blocks + 1)
	for i = 1, first_header - 1 do
		out:insert(blocks[i])
	end
	if #toc.content > 0 then
		out:insert(pandoc.Header(2, 'Table of Contents',
			pandoc.Attr(heading_id('Table of Contents'))))
		out:extend(pandoc.Blocks({ toc }):walk(strip_ids))
	end
	for i = first_header, #blocks do
		out:insert(blocks[i])
	end

	local meta = pandoc.Meta({})
	if html and title ~= '' then
		meta.pagetitle = title
	end
	return pandoc.Pandoc(out, meta)
end
