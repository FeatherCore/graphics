use super::*;

pub fn region_area(region: &Region) -> u64 {
    region
        .rects
        .iter()
        .map(|rect| {
            let rect = rect.normalize();
            if rect.is_empty() {
                0
            } else {
                rect.w as u64 * rect.h as u64
            }
        })
        .sum()
}

pub fn build_tiles_into(dirty: &Region, target: &Surface, policy: TilePolicy, tiles: &mut Region) {
    let target_bounds = target.bounds();
    let tile_width = policy.tile_width.max(1) as i32;
    let tile_height = policy.tile_height.max(1) as i32;
    let fallback = dirty.bounds().intersection(target_bounds);

    tiles.clear();
    for rect in &dirty.rects {
        let rect = rect.intersection(target_bounds);
        if rect.is_empty() {
            continue;
        }

        let x_start = rect.x / tile_width * tile_width;
        let y_start = rect.y / tile_height * tile_height;
        let x_end = rect.x + rect.w;
        let y_end = rect.y + rect.h;
        let mut y = y_start;
        while y < y_end {
            let mut x = x_start;
            while x < x_end {
                let tile = Rect::new(x, y, tile_width, tile_height)
                    .intersection(rect)
                    .intersection(target_bounds);
                tiles.append_tile(tile, fallback);
                if tiles.overflow {
                    return;
                }
                x += tile_width;
            }
            y += tile_height;
        }
    }
}
